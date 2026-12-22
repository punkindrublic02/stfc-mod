export function estimate(player, now, delay = 60, maxAge = 600, connected = true) {
  const fresh = connected && player.buffs_known === true && player.observed_at > 0 && player.observed_at <= now && now - player.observed_at <= maxAge;
  const artifactKnown = Number.isInteger(player.artifact_level) && player.artifact_level >= 0 && player.artifact_level <= 12;
  let percent = artifactKnown ? player.artifact_level : 0;
  let stacks = 0, unknown = 0, next = 0;
  const buffs = new Map();
  for (const b of player.buffs ?? []) {
    if (!b || !Number.isFinite(b.percent) || b.percent < 0 || b.percent > 4) continue;
    const old = buffs.get(String(b.id));
    if (!old) buffs.set(String(b.id), { ...b });
    else { old.expiry = Math.min(old.expiry, b.expiry); old.percent = Math.min(old.percent, b.percent); }
  }
  for (const b of buffs.values()) {
    if (!Number.isFinite(b.expiry) || b.expiry <= 0) { unknown++; continue; }
    if (b.expiry > now) next = next ? Math.min(next, b.expiry) : b.expiry;
    if (fresh && b.expiry > now + delay && b.percent > 0) { stacks++; percent += b.percent; }
  }
  return { fresh, artifactKnown, percent, stacks, unknown, next, incomplete: !fresh || !artifactKnown || unknown > 0 };
}
