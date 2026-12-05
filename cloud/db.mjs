import { createHash, randomBytes } from "node:crypto";
import { mkdirSync } from "node:fs";
import { dirname } from "node:path";
import { DatabaseSync } from "node:sqlite";

export const plans = Object.freeze({
  free: { label: "体验", quota: 30, memory: false },
  companion: { label: "陪伴", quota: 500, memory: false },
  agent: { label: "Personal Agent", quota: 1500, memory: true },
});

const dbPath = process.env.DB_PATH || "./data/pet.sqlite";
mkdirSync(dirname(dbPath), { recursive: true, mode: 0o700 });
export const db = new DatabaseSync(dbPath);
db.exec(`
  PRAGMA journal_mode = WAL;
  PRAGMA foreign_keys = ON;
  PRAGMA busy_timeout = 4000;
  CREATE TABLE IF NOT EXISTS devices (
    id TEXT PRIMARY KEY, secret_hash TEXT UNIQUE NOT NULL, plan TEXT NOT NULL DEFAULT 'free',
    expires_at INTEGER, billing_version INTEGER NOT NULL DEFAULT 0
  );
  CREATE TABLE IF NOT EXISTS usage (
    device TEXT REFERENCES devices(id), month TEXT, used INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (device, month)
  );
  CREATE TABLE IF NOT EXISTS turns (
    id TEXT PRIMARY KEY, device TEXT NOT NULL REFERENCES devices(id),
    mode TEXT NOT NULL, input TEXT NOT NULL, reply TEXT NOT NULL, mood TEXT NOT NULL,
    created_at INTEGER NOT NULL
  );
  CREATE INDEX IF NOT EXISTS turn_history ON turns(device, mode, created_at DESC);
  CREATE TABLE IF NOT EXISTS notes (
    device TEXT REFERENCES devices(id), kind TEXT, value TEXT NOT NULL,
    PRIMARY KEY (device, kind)
  );
  CREATE TABLE IF NOT EXISTS billing_events (id TEXT PRIMARY KEY, fingerprint TEXT NOT NULL);
`);

export const sha256 = value => createHash("sha256").update(value).digest("hex");
export const validId = value => typeof value === "string" && /^[a-zA-Z0-9_-]{1,64}$/.test(value);
export const validPlan = plan => Object.hasOwn(plans, plan);
export const period = () => new Date().toISOString().slice(0, 7);

export function issueDevice(id, rotate = false) {
  if (!validId(id)) throw new Error("Device ID must have 1–64 letters, digits, underscores or hyphens");
  const key = randomBytes(32).toString("base64url");
  if (rotate) {
    if (!db.prepare("UPDATE devices SET secret_hash=? WHERE id=?").run(sha256(key), id).changes) {
      throw new Error("Device does not exist");
    }
  } else {
    db.prepare("INSERT INTO devices (id, secret_hash) VALUES (?,?)").run(id, sha256(key));
  }
  return key;
}

export function authenticate(key) {
  if (typeof key !== "string" || !/^[\w-]{43}$/.test(key)) return null;
  return db.prepare("SELECT * FROM devices WHERE secret_hash=?").get(sha256(key));
}

export function entitlement(device, month = period()) {
  const active = device.expires_at > Date.now() ? device.plan : "free";
  const plan = plans[active];
  const used = db.prepare("SELECT used FROM usage WHERE device=? AND month=?").get(device.id, month)?.used ?? 0;
  return {
    plan: active, label: plan.label, quota: plan.quota, used, remaining: Math.max(plan.quota - used, 0),
    memory: plan.memory, month, expiresAt: active === "free" ? null : device.expires_at,
  };
}

export function reserve(device, month, quota) {
  return db.prepare(`
    INSERT INTO usage(device, month, used) VALUES (?, ?, 1)
    ON CONFLICT(device, month) DO UPDATE SET used=used+1 WHERE used < ?
  `).run(device, month, quota).changes === 1;
}

export function refund(device, month) {
  db.prepare("UPDATE usage SET used=MAX(used-1,0) WHERE device=? AND month=?").run(device, month);
}

export function history(device, mode, count) {
  const rows = db.prepare(`
    SELECT input,reply FROM turns WHERE device=? AND mode=? AND created_at>=?
    ORDER BY created_at DESC, rowid DESC LIMIT ?
  `).all(device, mode, Date.now() - 24 * 3600_000, count);
  return rows.reverse().flatMap(row => [
    { role: "user", content: row.input }, { role: "assistant", content: row.reply },
  ]);
}

export function saveTurn(turn, note) {
  db.exec("BEGIN IMMEDIATE");
  try {
    db.prepare("INSERT INTO turns VALUES(?,?,?,?,?,?,?)").run(
      turn.id, turn.device, turn.mode, turn.input, turn.reply, turn.mood, Date.now(),
    );
    if (note?.clear) db.prepare("DELETE FROM notes WHERE device=?").run(turn.device);
    else if (note) db.prepare(`
      INSERT INTO notes VALUES(?,?,?) ON CONFLICT(device,kind) DO UPDATE SET value=excluded.value
    `).run(turn.device, note.kind, note.value);
    db.exec("COMMIT");
  } catch (error) {
    db.exec("ROLLBACK");
    throw error;
  }
}

export function notes(device) {
  return Object.fromEntries(db.prepare("SELECT kind, value FROM notes WHERE device=?").all(device)
    .map(row => [row.kind, row.value]));
}

export function billing(event, fingerprint) {
  db.exec("BEGIN IMMEDIATE");
  try {
    const prior = db.prepare("SELECT fingerprint FROM billing_events WHERE id=?").get(event.id);
    if (prior) {
      if (prior.fingerprint !== fingerprint) throw new Error("Event ID already used");
      db.exec("COMMIT");
      return false;
    }
    const device = db.prepare("SELECT billing_version FROM devices WHERE id=?").get(event.device);
    if (!device) throw new Error("Unknown device");
    const apply = event.version > device.billing_version;
    if (apply) db.prepare("UPDATE devices SET plan=?,expires_at=?,billing_version=? WHERE id=?")
      .run(event.plan, event.expiresAt, event.version, event.device);
    db.prepare("INSERT INTO billing_events VALUES(?,?)").run(event.id, fingerprint);
    db.exec("COMMIT");
    return apply;
  } catch (error) {
    db.exec("ROLLBACK");
    throw error;
  }
}
