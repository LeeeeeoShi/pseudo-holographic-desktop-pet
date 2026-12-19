// Standalone observation script, not a passing regression test. Run with Node 24.
import assert from 'node:assert/strict';
import { createHmac, randomBytes } from 'node:crypto';
import { once } from 'node:events';
import { readFile } from 'node:fs/promises';

const secret = randomBytes(32).toString('hex');
Object.assign(process.env, {
  DB_PATH: ':memory:', BIND: '127.0.0.1', PORT: '0', DEMO_MODE: '0',
  BILLING_WEBHOOK_SECRET: secret, SILICONFLOW_API_KEY: 'mock-audio', DEEPSEEK_API_KEY: 'mock-chat',
});
const localFetch = globalThis.fetch;
const { db, issueDevice, validPlan } = await import('../../cloud/db.mjs');
const { wavFromPcm } = await import('../../cloud/providers.mjs');
let unavailable = false;
globalThis.fetch = async url => {
  assert.equal(url, 'https://api.siliconflow.cn/v1/audio/speech');
  if (unavailable) return new Response(null, { status: 503 });
  return new Response(wavFromPcm(Buffer.alloc(4800)), { headers: { 'Content-Type': 'audio/wav' } });
};
const { server } = await import('../../cloud/server.mjs');
try {
  if (!server.listening) await once(server, 'listening');
  const base = 'http://127.0.0.1:' + server.address().port;
  const key = issueDevice('audit');
  const headers = { Authorization: 'Bearer ' + key, 'Content-Type': 'application/json' };
  const read = text => localFetch(base + '/v1/turns?mode=read', {
    method: 'POST', headers, body: JSON.stringify({ text }),
  });
  const log = async (label, response) => {
    const data = await response.json();
    console.log(label, response.status, data.error ?? 'ok');
  };

  const plan = ['companion'];
  const body = JSON.stringify({ id: 'audit1', device: 'audit', version: 1, plan, expiresAt: Date.now() + 60000 });
  const time = String(Math.floor(Date.now() / 1000));
  const signature = createHmac('sha256', secret).update(time + '.' + body).digest('hex');
  console.log('validPlan(array):', validPlan(plan));
  await log('Array instead of plan name:', await localFetch(base + '/v1/billing/events', {
    method: 'POST', body, headers: { 'X-Billing-Timestamp': time, 'X-Billing-Signature': signature },
  }));

  const result = await read('🌻'.repeat(320));
  assert.equal(result.status, 200);
  const header = await readFile(new URL('../../firmware/src/cloud.h', import.meta.url), 'utf8');
  const capacity = Number(header.match(/char\s+reply\[(\d+)\]/)[1]);
  console.log('UTF-8 bytes + NUL vs Event.reply capacity:', Buffer.byteLength((await result.json()).reply) + 1, capacity);

  db.exec(`CREATE TEMP TRIGGER audit_refund BEFORE UPDATE OF used ON usage
           WHEN NEW.used < OLD.used BEGIN SELECT RAISE(FAIL,'simulated refund error'); END;`);
  try {
    unavailable = true;
    await log('TTS and refund failure:', await read('test'));
  } finally {
    db.exec('DROP TRIGGER audit_refund');
    unavailable = false;
  }
  await log('Next read after recovery:', await read('test'));
  await log('Delete after recovery:', await localFetch(base + '/v1/data', { method: 'DELETE', headers }));
} finally {
  globalThis.fetch = localFetch;
  await new Promise(resolve => server.close(resolve));
  db.close();
}
