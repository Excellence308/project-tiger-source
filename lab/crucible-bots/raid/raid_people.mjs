// SPDX-License-Identifier: GPL-2.0-or-later
// Who stands in the raid's volumes. The bots carry your identity, and the client counts a player monitor by it:
// when one of them fell to his death, both monitors you stood in went to 0 and stayed there until you had walked out and in again
// So a monitor's count is everybody who stands in its box, you and the bots, as the
// brains last wrote it (content/generated/bot-poses.json), or the client's own count where that is more. The scripts' question
// whether everybody is in there (monitor_all) is answered the same way: the host has no answer to it. The boxes are the content's
// own (content/generated/bundles-export/<world>.places.json); without the brains' word the client's count stands.
import { existsSync, readFileSync } from "node:fs";

const HIGH = 1.5;                                                     // m a body's place may be over or under its box (as for the plates)
export const boxName = (row, volumes) => [row.replace(/pm_volume$/, "_volume"), row.replace(/pm_(?=[a-z0-9_]+$)/, "tv_")].find((n) => n !== row && volumes[n]);

export function makePeople({ note = () => {} } = {}) {
    const mons = new Map();                                           // "bundle:index" -> { name, box, client, count, all }
    let world;
    const inside = (q, [lo, hi]) => q[0] >= lo[0] && q[0] <= hi[0] && q[1] >= lo[1] && q[1] <= hi[1] && q[2] >= lo[2] - HIGH && q[2] <= hi[2] + HIGH;
    // Everybody on his feet: you and the bots. Undefined when the brains say nothing, or speak of another world.
    const people = (poses) => (!poses || (poses.world && poses.world !== world) ? undefined
        : [...(Array.isArray(poses.you) ? [poses.you] : []), ...Object.values(poses.poses ?? {})]);
    return {
        get on() { return mons.size > 0; },
        load(name, exportFile, placesFile) {
            mons.clear(); world = name;
            if (!existsSync(exportFile) || !existsSync(placesFile)) { note(`# people: no ${existsSync(exportFile) ? "places" : "export"} of ${name}: the client's own counts`); return; }
            const volumes = JSON.parse(readFileSync(placesFile, "utf8")).volumes ?? {};
            for (const b of JSON.parse(readFileSync(exportFile, "utf8")).bundles ?? []) for (const r of b.rows ?? []) {
                const v = r.typeId === 28 ? boxName(r.name, volumes) : undefined;
                if (v) mons.set(`${b.bundle >>> 0}:${r.typeIndex}`, { name: r.name, box: volumes[v], client: 0, count: 0, all: false });
            }
            note(`# people: ${mons.size} volumes of ${name} counted with you and the bots`);
        },
        // The client's report of one monitor: the count to hand on.
        report(msg, poses) {
            const m = mons.get(`${msg.bundle >>> 0}:${msg.type_index}`);
            if (!m) return msg.count;
            m.client = msg.count;
            const all = people(poses);
            m.count = all ? Math.max(m.client, all.filter((q) => inside(q, m.box)).length) : m.client;
            return m.count;
        },
        // A phase began (again): the scripts may have forgotten who stands where, so it is all said once more.
        again() { for (const m of mons.values()) { m.count = 0; m.all = false; } },
        // Once a tick: the reports that differ from the last ones.
        tick(poses) {
            const all = people(poses), out = [];
            for (const [key, m] of mons) {
                const here = all ? all.filter((q) => inside(q, m.box)).length : 0;
                const n = all ? Math.max(m.client, here) : m.client, whole = !!all && all.length > 0 && here === all.length;
                const [bundle, type_index] = key.split(":").map(Number);
                if (n !== m.count) { m.count = n; out.push({ type: "player_monitor", bundle, type_index, count: n }); note(`# people: ${m.name}: ${n} (the client says ${m.client})`); }
                if (whole !== m.all) { m.all = whole; out.push({ type: "monitor_all", bundle, type_index, all: whole }); }
            }
            return out;
        },
    };
}
