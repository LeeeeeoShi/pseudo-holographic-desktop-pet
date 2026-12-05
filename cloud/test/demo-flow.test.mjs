import assert from "node:assert/strict";
import { once } from "node:events";
import { mkdtemp, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";

test("the LAN demo works without provider credentials", async () => {
  const directory = await mkdtemp(join(tmpdir(), "jianyao-demo-"));
  Object.assign(process.env, {
    DB_PATH: join(directory, "pet.sqlite"), BIND: "127.0.0.1", PORT: "0",
    DEMO_MODE: "1", DEEPSEEK_API_KEY: "", SILICONFLOW_API_KEY: "", BILLING_WEBHOOK_SECRET: "",
  });
  const { issueDevice, db } = await import("../db.mjs");
  const { server } = await import("../server.mjs");
  if (!server.listening) await once(server, "listening");
  try {
    const base = "http://127.0.0.1:" + server.address().port;
    assert.deepEqual(await (await fetch(base + "/health")).json(), { status: "ok", demo: true });
    const authorization = "Bearer " + issueDevice("demo-device");
    for (const [index, mode] of ["companion", "study", "read"].entries()) {
      const res = await fetch(base + "/v1/turns?mode=" + mode, {
        method: "POST", headers: { authorization, "Content-Type": "application/json" },
        body: JSON.stringify({ text: "演示输入" }),
      });
      assert.equal(res.status, 200);
      const turn = await res.json();
      assert.equal(turn.demo, true);
      assert.equal(turn.usage.remaining, 29 - index);
      const audio = await fetch(base + turn.audio, { headers: { authorization } });
      assert.equal(audio.status, 200);
      const fixture = await readFile(new URL("../demo/" + mode + ".wav", import.meta.url));
      assert.deepEqual(Buffer.from(await audio.arrayBuffer()), fixture);
    }
  } finally {
    await new Promise(resolve => server.close(resolve));
    db.close();
    await rm(directory, { recursive: true, force: true });
  }
});
