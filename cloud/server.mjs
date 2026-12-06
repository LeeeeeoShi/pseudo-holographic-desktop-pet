import { createHmac, randomUUID, timingSafeEqual } from "node:crypto";
import { createServer } from "node:http";
import {
  authenticate, billing, db, entitlement, history, notes, period,
  refund, reserve, saveTurn, sha256, validId, validPlan,
} from "./db.mjs";
import { chat, demo, demoText, speech, transcribe } from "./providers.mjs";
import { persona } from "./persona.mjs";

const maxUpload = 44 + 32000 * 12;
const historyAge = 24 * 3600_000;
const audioAge = 5 * 60_000;
const active = new Set();
const audioCache = new Map();
const memoryDisabled = "这个套餐暂时不能保存长期笔记。";
const billingSecret = process.env.BILLING_WEBHOOK_SECRET;

class HttpError extends Error {
  constructor(status, code) {
    super(code);
    this.status = status;
  }
}

if (!demo && (!process.env.DEEPSEEK_API_KEY || !process.env.SILICONFLOW_API_KEY)) {
  console.error("Set DEEPSEEK_API_KEY and SILICONFLOW_API_KEY, or use DEMO_MODE=1.");
  process.exit(1);
}
if (billingSecret && Buffer.byteLength(billingSecret) < 32) {
  console.error("BILLING_WEBHOOK_SECRET needs at least 32 bytes.");
  process.exit(1);
}

function json(res, status, payload) {
  if (res.destroyed) return;
  const body = JSON.stringify(payload);
  res.writeHead(status, {
    "Content-Type": "application/json; charset=utf-8",
    "Content-Length": Buffer.byteLength(body),
    "Cache-Control": "no-store",
  });
  res.end(body);
}

function bytes(req, limit) {
  const header = req.headers["content-length"];
  if (header !== undefined) {
    const length = Number(header);
    if (!Number.isSafeInteger(length) || length < 1) throw new HttpError(411, "length_required");
    if (length > limit) {
      req.resume();
      throw new HttpError(413, "body_too_large");
    }
    return new Promise((resolve, reject) => {
      const data = Buffer.alloc(length);
      let received = 0;
      req.on("data", chunk => {
        if (received + chunk.length > length) {
          reject(new HttpError(400, "invalid_body"));
          return;
        }
        chunk.copy(data, received);
        received += chunk.length;
      });
      req.once("aborted", () => reject(new HttpError(400, "aborted")));
      req.once("error", reject);
      req.once("end", () => received === length ? resolve(data) : reject(new HttpError(400, "invalid_body")));
    });
  }
  const te = String(req.headers["transfer-encoding"] || "").toLowerCase();
  if (!te.includes("chunked")) throw new HttpError(411, "length_required");
  return new Promise((resolve, reject) => {
    const chunks = [];
    let received = 0;
    let settled = false;
    const fail = err => {
      if (settled) return;
      settled = true;
      reject(err);
    };
    req.on("data", chunk => {
      if (settled) return;
      received += chunk.length;
      if (received > limit) {
        req.resume();
        fail(new HttpError(413, "body_too_large"));
        return;
      }
      chunks.push(chunk);
    });
    req.once("aborted", () => fail(new HttpError(400, "aborted")));
    req.once("error", err => fail(err));
    req.once("end", () => {
      if (settled) return;
      settled = true;
      if (received < 1) reject(new HttpError(400, "invalid_body"));
      else resolve(Buffer.concat(chunks, received));
    });
  });
}

function parse(data) {
  try {
    const value = JSON.parse(data);
    if (!value || typeof value !== "object" || Array.isArray(value)) throw new Error();
    return value;
  } catch {
    throw new HttpError(400, "invalid_json");
  }
}

function canonicalWav(data) {
  if (data.length < 44 + 3200 || data.toString("ascii", 0, 4) !== "RIFF"
    || data.toString("ascii", 8, 16) !== "WAVEfmt "
    || data.readUInt32LE(16) !== 16 || data.readUInt16LE(20) !== 1
    || data.readUInt16LE(22) !== 1 || data.readUInt32LE(24) !== 16000
    || data.readUInt32LE(28) !== 32000 || data.readUInt16LE(32) !== 2
    || data.readUInt16LE(34) !== 16 || data.toString("ascii", 36, 40) !== "data"
    || data.readUInt32LE(4) !== data.length - 8
    || data.readUInt32LE(40) !== data.length - 44 || data.length % 2) {
    throw new HttpError(422, "invalid_wav");
  }
  return data;
}

function command(input, access) {
  const remember = input.match(/^(?:(?:请|麻烦)?(?:你|帮我)?)(?:记一下|记住(?:一下)?)[，, ]*(?:我的)?(学习目标|偏好)(.*)$/u);
  if (remember) {
    const value = Array.from(remember[2].trim()
      .replace(/^(?:[：:，,]\s*|(?:是|为)\s*(?:[：:，,]\s*)?)/u, "")
      .trim()).slice(0, 120).join("");
    if (value) {
      if (!access.memory) return { reply: memoryDisabled, mood: "calm" };
      return {
        reply: remember[1] === "学习目标" ? "好，我记下你的学习目标了。" : "好，我记下你的偏好啦。",
        mood: "warm",
        note: { kind: remember[1] === "学习目标" ? "学习目标" : "个人偏好", value },
      };
    }
  }
  if (/^(?:请|帮我)?(?:清除|清空|删除)(?:我的)?长期(?:记忆|笔记)[。！! ]*$/u.test(input)) {
    return { reply: "长期笔记已经清除。", mood: "calm", note: { clear: true } };
  }
  return null;
}

function trimAudioCache() {
  const now = Date.now();
  for (const [id, item] of audioCache) if (item.expires <= now) audioCache.delete(id);
  while (audioCache.size > 32) audioCache.delete(audioCache.keys().next().value);
}

async function runStage(code, execute) {
  try {
    return await execute();
  } catch (error) {
    if (error?.name === "AbortError") throw error;
    console.error(code + ":", error.message);
    throw new HttpError(502, code);
  }
}

async function turn(req, res, device, mode) {
  const month = period();
  const access = entitlement(device, month);
  if (!demo && !access.remaining) throw new HttpError(429, "quota_exceeded");
  const type = String(req.headers["content-type"] || "").split(";", 1)[0].trim().toLowerCase();
  if (type !== "audio/wav" && type !== "application/json") throw new HttpError(415, "unsupported_input");
  if (active.has(device.id) || active.size >= 12) throw new HttpError(429, "busy");
  const controller = new AbortController();
  res.once("close", () => { if (!res.writableEnded) controller.abort(); });
  const signal = AbortSignal.any([controller.signal, AbortSignal.timeout(50_000)]);
  let reserved = false;
  let committed = false;
  active.add(device.id);
  try {
    const body = await bytes(req, type === "audio/wav" ? maxUpload : 4096);
    const data = type === "audio/wav" ? canonicalWav(body) : parse(body);
    if (!demo) {
      if (!reserve(device.id, month, access.quota)) throw new HttpError(429, "quota_exceeded");
      reserved = true;
    }
    const raw = type === "audio/wav" ? await runStage("asr_unavailable", () => transcribe(data, signal)) : data.text;
    const input = typeof raw === "string" ? Array.from(raw.trim()).slice(0, 320).join("") : "";
    if (!input) throw new HttpError(422, "no_speech");
    const direct = mode === "read" ? { reply: demo ? demoText : input, mood: "calm" }
      : demo ? null : command(input, access);
    const answer = direct ?? await runStage("chat_unavailable", () => chat(
      mode, input, history(device.id, mode, access.memory ? 12 : 6), access.memory ? notes(device.id) : {}, signal,
    ));
    const audio = await runStage("tts_unavailable", () => speech(answer.reply, mode, signal));
    signal.throwIfAborted();
    const id = randomUUID();
    saveTurn({ ...answer, id, device: device.id, mode, input }, answer.note);
    committed = true;
    audioCache.set(id, { device: device.id, audio, expires: Date.now() + audioAge });
    trimAudioCache();
    json(res, 200, {
      id, transcript: input, reply: answer.reply, mood: answer.mood,
      audio: "/v1/turns/" + id + "/audio", usage: entitlement(device, month), demo,
    });
  } finally {
    if (reserved && !committed) refund(device.id, month);
    active.delete(device.id);
  }
}

async function billingWebhook(req, res) {
  if (!billingSecret) throw new HttpError(404, "not_found");
  const timestamp = req.headers["x-billing-timestamp"];
  const signature = req.headers["x-billing-signature"];
  if (typeof timestamp !== "string" || !/^\d{10}$/.test(timestamp)
    || Math.abs(Date.now() / 1000 - Number(timestamp)) > 300
    || typeof signature !== "string" || !/^[a-f0-9]{64}$/.test(signature)) {
    throw new HttpError(401, "bad_signature");
  }
  const raw = await bytes(req, 4096);
  const expected = createHmac("sha256", billingSecret).update(timestamp + ".").update(raw).digest();
  if (!timingSafeEqual(expected, Buffer.from(signature, "hex"))) throw new HttpError(401, "bad_signature");
  const evt = parse(raw);
  if (!validId(evt.id) || !validId(evt.device) || !validPlan(evt.plan)
    || !Number.isSafeInteger(evt.version) || evt.version <= 0
    || (evt.plan !== "free" && (!Number.isSafeInteger(evt.expiresAt) || evt.expiresAt <= 0))) {
    throw new HttpError(400, "invalid_event");
  }
  const event = { id: evt.id, device: evt.device, version: evt.version, plan: evt.plan,
    expiresAt: evt.plan === "free" ? null : evt.expiresAt };
  try {
    json(res, 200, { applied: billing(event, sha256(JSON.stringify(event))) });
  } catch (error) {
    if (["Unknown device", "Event ID already used"].includes(error.message)) throw new HttpError(409, "conflicting_event");
    throw error;
  }
}

export const server = createServer({ requestTimeout: 20000, headersTimeout: 10000 }, async (req, res) => {
  try {
    const url = new URL(req.url, "http://localhost");
    const path = url.pathname;
    if (path === "/health" && req.method === "GET") return json(res, 200, { status: "ok", demo });
    if (path === "/v1/billing/events" && req.method === "POST") return await billingWebhook(req, res);
    const device = authenticate(req.headers.authorization?.match(/^Bearer (\S+)$/i)?.[1]);
    if (!device) throw new HttpError(401, "invalid_device");
    if (path === "/v1/device" && req.method === "GET") {
      return json(res, 200, { id: device.id, persona, usage: entitlement(device), demo });
    }
    if (path === "/v1/data" && req.method === "DELETE") {
      if (active.has(device.id)) throw new HttpError(409, "busy");
      db.exec("BEGIN IMMEDIATE");
      try {
        db.prepare("DELETE FROM turns WHERE device=?").run(device.id);
        db.prepare("DELETE FROM notes WHERE device=?").run(device.id);
        db.exec("COMMIT");
      } catch (error) {
        db.exec("ROLLBACK");
        throw error;
      }
      for (const [id, item] of audioCache) if (item.device === device.id) audioCache.delete(id);
      return json(res, 200, { deleted: true });
    }
    if (path === "/v1/turns" && req.method === "POST") {
      const mode = url.searchParams.get("mode") || "companion";
      if (!["companion", "study", "read"].includes(mode)) throw new HttpError(400, "invalid_mode");
      return await turn(req, res, device, mode);
    }
    const match = path.match(/^\/v1\/turns\/([0-9a-f-]{36})\/audio$/);
    if (match && req.method === "GET") {
      const item = audioCache.get(match[1]);
      if (!item || item.device !== device.id || item.expires <= Date.now()) throw new HttpError(404, "audio_missing");
      res.writeHead(200, { "Content-Type": "audio/wav", "Content-Length": item.audio.length, "Cache-Control": "no-store" });
      return res.end(item.audio);
    }
    throw new HttpError(404, "not_found");
  } catch (error) {
    if (!(error instanceof HttpError) && error?.name !== "AbortError") console.error("Request failed:", error.message);
    json(res, error.status || 502, { error: error.status ? error.message : "cloud_unavailable" });
  }
});
function cleanup() {
  trimAudioCache();
  db.prepare("DELETE FROM turns WHERE created_at < ?").run(Date.now() - historyAge);
}
cleanup();
setInterval(cleanup, 5 * 60_000).unref();
server.listen(Number(process.env.PORT || 8080), process.env.BIND || "127.0.0.1", () => {
  console.log("Jianyao API listening at", server.address(), demo ? "(demo)" : "");
});
