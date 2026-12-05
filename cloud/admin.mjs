import { db, entitlement, issueDevice, validId, validPlan } from "./db.mjs";

try {
  const [action, id, plan, days] = process.argv.slice(2);
  if (!validId(id)) throw new Error("Commands: issue DEVICE | rotate DEVICE | status DEVICE | plan DEVICE PLAN DAYS");
  if (action === "issue" || action === "rotate") {
    console.log(issueDevice(id, action === "rotate"));
  } else {
    if (action === "plan") {
      const duration = Number(days);
      if (!validPlan(plan) || (plan !== "free" && (!Number.isInteger(duration) || duration < 1 || duration > 3660))) {
        throw new Error("Use free, companion or agent. Paid plans need 1–3660 days.");
      }
      db.prepare("UPDATE devices SET plan=?,expires_at=?,billing_version=billing_version+1 WHERE id=?")
        .run(plan, plan === "free" ? null : Date.now() + duration * 86400_000, id);
    } else if (action !== "status") {
      throw new Error("Unknown command");
    }
    const device = db.prepare("SELECT * FROM devices WHERE id=?").get(id);
    if (!device) throw new Error("Unknown device");
    console.log(JSON.stringify(entitlement(device), null, 2));
  }
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
