import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHmac } from "node:crypto";
import { once } from "node:events";
import { mkdtemp, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";
import { fileURLToPath } from "node:url";

test("K10 HTTP contract: provider routing, playback, subscriptions and device isolation", async t => {
  const scratch = await mkdtemp(join(tmpdir(), "jianyao-check-"));
  const networkFetch = globalThis.fetch;
  const testSecret = "local-test-signing-secret-for-regression-check";
  Object.assign(process.env, {
    DB_PATH: join(scratch, "pet.sqlite"),
    BIND: "127.0.0.1",
    PORT: "0",
    DEMO_MODE: "0",
    DEEPSEEK_API_KEY: "mock-chat",
    SILICONFLOW_API_KEY: "mock-audio",
    BILLING_WEBHOOK_SECRET: testSecret,
  });

  const { db, issueDevice } = await import("../db.mjs");
  const { wavFromPcm } = await import("../providers.mjs");
  t.after(async () => {
    db.close();
    await rm(scratch, { recursive: true, force: true });
  });

  const pcm = Buffer.alloc(4800);
  for (let i = 0; i < pcm.length; i += 2) pcm.writeInt16LE(Math.round(2000 * Math.sin(i / 13)), i);
  const recording = wavFromPcm(pcm);
  const requests = [];
  let failSpeech = false;
  let badSpeech = false;
  let blankChat = false;
  let fencedChat = false;
  let asrText = "帮我练习英语";
  globalThis.fetch = async (url, options) => {
    try {
      assert.equal(options.method, "POST");
      const body = options.body;
      if (url === "https://api.siliconflow.cn/v1/audio/transcriptions") {
        assert.equal(options.headers.Authorization, "Bearer mock-audio");
        assert.ok(body.get("model"));
        const audio = body.get("file");
        assert.equal(audio.type, "audio/wav");
        assert.deepEqual(Buffer.from(await audio.arrayBuffer()), recording);
        requests.push({ kind: "asr" });
        return Response.json({ text: asrText });
      }
      if (url === "https://api.deepseek.com/chat/completions") {
        assert.equal(options.headers.Authorization, "Bearer mock-chat");
        const chat = JSON.parse(body);
        assert.equal(chat.response_format.type, "json_object");
        assert.match(chat.messages[0].content, /洛见瑶.*虚拟桌宠.*20岁/);
        assert.equal(chat.messages.filter(msg => msg.role === "system").length, 1);
        assert.match(chat.messages[0].content, /JSON/);
        requests.push({ kind: "chat", chat });
        const payload = JSON.stringify({ reply: "先练习自我介绍吧。", mood: "warm" });
        return Response.json({ choices: [{ message: {
          content: blankChat ? " " : fencedChat ? "```json\n" + payload + "\n```" : payload,
        } }] });
      }
      if (url === "https://api.siliconflow.cn/v1/audio/speech") {
        assert.equal(options.headers.Authorization, "Bearer mock-audio");
        const speech = JSON.parse(body);
        assert.equal(speech.response_format, "wav");
        assert.equal(speech.sample_rate, 16000);
        assert.ok(speech.voice && speech.model && speech.input);
        requests.push({ kind: "tts", speech });
        if (failSpeech) return new Response(null, { status: 503 });
        if (badSpeech) return new Response(Buffer.alloc(44), { headers: { "Content-Type": "audio/wav" } });
        return new Response(wavFromPcm(pcm), { headers: { "Content-Type": "audio/wav" } });
      }
      throw new Error("Unexpected provider destination");
    } catch (error) {
      requests.push({ kind: "mock-failure", error });
      throw error;
    }
  };
  t.after(() => { globalThis.fetch = networkFetch; });

  const { server } = await import("../server.mjs");
  if (!server.listening) await once(server, "listening");
  t.after(() => new Promise((resolve, reject) => server.close(error => error ? reject(error) : resolve())));
  const base = "http://127.0.0.1:" + server.address().port;
  let deviceKey = issueDevice("first");
  const otherKey = issueDevice("other");

  const call = (path, options = {}, key = deviceKey) => networkFetch(base + path, {
    ...options, headers: { Authorization: "Bearer " + key, ...options.headers },
  });
  const turn = (mode, text) => call("/v1/turns?mode=" + mode, {
    method: "POST",
    headers: { "Content-Type": text === undefined ? "audio/wav" : "application/json" },
    body: text === undefined ? recording : JSON.stringify({ text }),
  });
  const status = async () => {
    const result = await call("/v1/device");
    assert.equal(result.status, 200);
    return result.json();
  };

  assert.deepEqual(await (await call("/health")).json(), { status: "ok", demo: false });
  assert.equal((await call("/v1/device", {}, "wrong")).status, 401);
  assert.equal((await status()).persona.age, 20);
  assert.equal((await status()).usage.remaining, 30);

  const first = await turn("study");
  assert.equal(first.status, 200, JSON.stringify(requests));
  const firstTurn = await first.json();
  assert.equal(firstTurn.transcript, asrText);
  assert.equal(firstTurn.usage.remaining, 29);
  assert.deepEqual(requests.map(item => item.kind), ["asr", "chat", "tts"]);
  assert.equal(requests.at(-1).speech.input, firstTurn.reply);
  assert.match(requests[1].chat.messages[0].content, /先看目标和卡点/);
  const audio = await call(firstTurn.audio);
  assert.equal(audio.headers.get("content-type"), "audio/wav");
  assert.deepEqual(Buffer.from(await audio.arrayBuffer()), wavFromPcm(pcm));
  assert.equal((await call(firstTurn.audio, {}, otherKey)).status, 404);

  assert.equal((await turn("study", "那就开始")).status, 200);
  const context = requests.filter(item => item.kind === "chat").at(-1).chat.messages;
  assert.deepEqual(context.slice(-3).map(msg => msg.content), [asrText, firstTurn.reply, "那就开始"]);
  const beforeRead = requests.length;
  const read = await (await turn("read", "今晚有月亮")).json();
  assert.equal(read.reply, "今晚有月亮");
  assert.deepEqual(requests.slice(beforeRead).map(item => item.kind), ["tts"]);

  const priorUsage = (await status()).usage.used;
  failSpeech = true;
  const speechError = await turn("companion", "你好");
  assert.equal(speechError.status, 502);
  assert.equal((await speechError.json()).error, "tts_unavailable");
  failSpeech = false;
  badSpeech = true;
  assert.equal((await (await turn("companion", "你好")).json()).error, "tts_unavailable");
  badSpeech = false;
  blankChat = true;
  assert.equal((await (await turn("companion", "你好")).json()).error, "chat_unavailable");
  blankChat = false;
  asrText = "";
  assert.equal((await turn("study")).status, 422);
  assert.equal((await status()).usage.used, priorUsage);

  async function bill({ version, plan = "agent", expiresAt = Date.now() + 86400000, id = "event" + version }, valid = true) {
    const body = JSON.stringify({ id, device: "first", version, plan, expiresAt });
    const time = String(Math.floor(Date.now() / 1000));
    const sig = createHmac("sha256", testSecret).update(time + ".").update(body).digest("hex");
    return call("/v1/billing/events", {
      method: "POST",
      headers: { "X-Billing-Timestamp": time, "X-Billing-Signature": valid ? sig : "0".repeat(64) },
      body,
    });
  }
  const upgrade = { version: 2, expiresAt: Date.now() + 86400000 };
  assert.equal((await bill(upgrade, false)).status, 401);
  assert.deepEqual(await (await bill(upgrade)).json(), { applied: true });
  assert.deepEqual(await (await bill(upgrade)).json(), { applied: false });
  assert.deepEqual(await (await bill({ version: 1, plan: "free" })).json(), { applied: false });
  assert.equal((await status()).usage.plan, "agent");
  assert.equal((await turn("companion", "记住我的学习目标：练习英语口语")).status, 200);
  assert.equal((await turn("companion", "请帮我记住我的偏好：是非判断题")).status, 200);
  assert.equal((await turn("companion", "我想开始练习")).status, 200);
  const agentContext = requests.filter(item => item.kind === "chat").at(-1).chat.messages[0].content;
  assert.match(agentContext, /练习英语口语/);
  assert.match(agentContext, /是非判断题/);

  // Accept Content-Type parameters, chunked transfer encoding, and fenced JSON replies.
  fencedChat = true;
  const chunkedBody = new ReadableStream({
    start(controller) {
      controller.enqueue(new TextEncoder().encode('{"text":"'));
      controller.enqueue(new TextEncoder().encode('chunked请求"}'));
      controller.close();
    },
  });
  const chunkedRes = await call("/v1/turns?mode=companion", {
    method: "POST",
    headers: { "Content-Type": "application/json; charset=utf-8" },
    body: chunkedBody,
    duplex: "half",
  });
  assert.equal(chunkedRes.status, 200);
  assert.equal((await chunkedRes.json()).reply, "先练习自我介绍吧。");
  fencedChat = false;

  assert.equal((await call("/v1/data", { method: "DELETE" })).status, 200);
  assert.equal((await turn("companion", "我们聊过什么")).status, 200);
  const erased = requests.filter(item => item.kind === "chat").at(-1).chat.messages;
  assert.doesNotMatch(erased[0].content, /练习英语口语/);
  assert.equal(erased.length, 2);
  assert.equal((await call(firstTurn.audio)).status, 404);

  execFileSync(process.execPath, [fileURLToPath(new URL("../admin.mjs", import.meta.url)), "plan", "first", "companion", "30"]);
  assert.equal((await status()).usage.plan, "companion");
  const expiry = await bill({ version: 3, expiresAt: Date.now() - 1000 });
  assert.equal(expiry.status, 200);
  assert.deepEqual(await expiry.json(), { applied: true });
  assert.equal((await status()).usage.plan, "free");
  const month = (await status()).usage.month;
  db.prepare("UPDATE usage SET used=30 WHERE device=? AND month=?").run("first", month);
  const callsBeforeLimit = requests.length;
  const denied = await turn("companion", "你好");
  assert.equal(denied.status, 429);
  assert.equal((await denied.json()).error, "quota_exceeded");
  assert.equal(requests.length, callsBeforeLimit);
  const oldKey = deviceKey;
  deviceKey = issueDevice("first", true);
  assert.equal((await call("/v1/device", {}, oldKey)).status, 401);
  assert.equal((await (await call("/v1/device", {}, otherKey)).json()).usage.used, 0);
});
