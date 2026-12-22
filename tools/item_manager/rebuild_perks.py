#!/usr/bin/env python3
"""Collect active subclass ability rows, step-selected sandbox perks (0x798..0x838), and
derived armor character stats (Defense=1, Intellect=5, Discipline=6, Strength=7) from
owned 56578 talent grids and ps4/fixtures/56578/items/stat-curves.json.

Spec formats:
  --subclass / --primary / --special / --heavy / --item:
      <grid>:<active_csv>[:<roll8_hex>]     (an active entry is <node> or <node>=<state byte>)
  --stat-item:
      <eq_idx>:<grid>:<active_csv>:<roll8_hex>:<level>:<curve_offset>
"""
import argparse
import importlib.util
import json
import os
import struct
import sys
from pathlib import Path

if "D1_PKGDIR" in os.environ and "D1_PKG_DIR" not in os.environ:
    os.environ["D1_PKG_DIR"] = os.environ["D1_PKGDIR"]

ROOT = Path(__file__).resolve().parents[2]
SETUP = ROOT / "tools" / "ps4_setup"
STAT_CURVES_PATH = ROOT / "ps4" / "fixtures" / "56578" / "items" / "stat-curves.json"

TAG_STEP_LIST = 0x808016DE
TAG_STAT_LIST = 0x80801787
TAG_PERK_LIST = 0x80804628


def load_stat_curves() -> tuple[dict[int, list[list[float]]], dict[int, dict[int, float]]]:
    """Load stat curves and per-slot stat weight fractions directly from stat-curves.json.
    In stat-curves.json, each slot_weights entry is [slot_key, weight] where equipment index
    is (slot_key >> 8) (e.g. 257>>8=1 Helm, 513>>8=2 Gauntlets, 768>>8=3 Chest, 1024>>8=4 Legs,
    1280>>8=5 Class Item, 2816>>8=11 Ghost, 4096>>8=16 Artifact).
    """
    curves: dict[int, list[list[float]]] = {}
    slot_scales: dict[int, dict[int, float]] = {}
    # A missing or unreadable curve file must fail the run (the caller skips the write): returning
    # empty curves would make every derived stat 0 and overwrite the stored armor stats with zeros.
    data = json.loads(STAT_CURVES_PATH.read_text(encoding="utf-8"))
    for row in data.get("data", []):
        idx = int(row["index"])
        if row.get("points"):
            curves[idx] = row["points"]
        sw = row.get("slot_weights") or []
        if sw:
            total = float(sum(int(w) for _, w in sw))
            if total > 0.0:
                slot_scales[idx] = {int(k) >> 8: float(w) / total for k, w in sw}
    return curves, slot_scales


def interp_curve(points: list[list[float]], x: float) -> float:
    if not points:
        return 0.0
    if x <= points[0][0]:
        return float(points[0][1])
    for i in range(1, len(points)):
        x0, y0 = points[i - 1]
        x1, y1 = points[i]
        if x <= x1:
            if x1 == x0:
                return float(y1)
            t = (x - x0) / (x1 - x0)
            return float(y0 + t * (y1 - y0))
    return float(points[-1][1])


def load_talent_grid():
    path = SETUP / "d1-talent-grid.py"
    spec = importlib.util.spec_from_file_location("d1_talent_grid", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def parse_roll_hex(roll_hex: str) -> bytes:
    raw = bytes.fromhex(roll_hex) if roll_hex else bytes(8)
    return raw.ljust(8, b"\x00")[:8]


def parse_spec(spec: str) -> tuple[int, list[int], bytes]:
    parts = spec.split(":")
    grid = int(parts[0], 0)
    nodes = [int(x.partition("=")[0]) for x in parts[1].split(",") if x.strip()] if len(parts) > 1 else []
    roll = parse_roll_hex(parts[2]) if len(parts) > 2 else bytes(8)
    return grid, nodes, roll


def parse_states(spec: str) -> dict[int, int]:
    """The element's state byte of each active node the spec gives one for."""
    parts = spec.split(":")
    entries = [x.partition("=") for x in parts[1].split(",")] if len(parts) > 1 else []
    return {int(node): int(state) for node, _, state in entries if state.strip()}


def roll_step(node, roll_bytes: bytes, states: dict[int, int]) -> int:
    """The step (or option) a node shows: an option node's is its byte % count, active or not; a
    multi-step node's is its state byte - 1 when active, else its byte % count."""
    if not node.get("roll"):
        return 0
    kind, byte, count = node["roll"]
    if kind == "multi" and states.get(node["index"]):
        return min(states[node["index"]] - 1, count - 1)
    if byte < 0:
        return count - 1 if kind == "option" else 0
    return roll_bytes[byte] % count


def dedup_perks(plist: list[int], limit: int) -> list[int]:
    out: list[int] = []
    seen: set[int] = set()
    for p in plist:
        if p != 256 and p not in seen and len(out) < limit:
            seen.add(p)
            out.append(p)
    return out


def perks_for_spec(tg, spec: str | None, limit: int) -> list[int]:
    """Collect sandbox perk indices from active nodes, selecting only the active step's
    0x80804628 perk list when a random multi-step node has per-step perk lists.
    """
    if not spec:
        return []
    g, active_list, roll_bytes = parse_spec(spec)
    if g == 0xFFFF or not active_list:
        return []
    active = set(active_list)
    states = parse_states(spec)
    _, d, nodes = tg.read_grid(g)

    collected: list[int] = []
    for n in nodes:
        s0, s1 = n["steps"], n["end"]
        steps_cnt = 1
        perk_lists: list[list[int]] = []
        for p in range(s0, s1 - 8, 4):
            t = struct.unpack_from("<I", d, p)[0]
            if t == TAG_STEP_LIST and p >= 8:
                steps_cnt = int(struct.unpack_from("<Q", d, p - 8)[0])
            elif t == TAG_PERK_LIST and p >= 8:
                cnt = int(struct.unpack_from("<Q", d, p - 8)[0])
                if 0 < cnt < 64 and p + 8 + cnt * 2 <= s1:
                    perks = list(struct.unpack_from(f"<{cnt}H", d, p + 8))
                    perk_lists.append(perks)

        is_random_multi = steps_cnt > 1
        step_idx = roll_step(n, roll_bytes, states)

        if n["index"] not in active or not perk_lists:
            continue
        if is_random_multi and len(perk_lists) == steps_cnt:
            collected.extend(perk_lists[step_idx])
        elif len(perk_lists) == 1:
            collected.extend(perk_lists[0])
        elif step_idx < len(perk_lists):
            collected.extend(perk_lists[step_idx])
        else:
            collected.extend(perk_lists[0])

    return dedup_perks(collected, limit)


def ability_options_for_spec(tg, spec: str | None) -> list[tuple[int, int]]:
    """(option, target row) pairs on an item's active nodes: how exotic armour changes an ability
    (Celestial Nighthawk's Golden Gun, Bones of Eao's jump). The subclass grid uses the same option
    hashes for the same rows, so they merge into the matching ability row.
    shortcut: ignores per-step selection on random nodes (no exotic node seen with one)."""
    if not spec:
        return []
    g, active, _ = parse_spec(spec)
    if g == 0xFFFF or not active:
        return []
    _, d, nodes = tg.read_grid(g)
    out = []
    for i in active:
        if not 0 <= i < len(nodes):
            continue
        n = nodes[i]
        for ltag, at, count in tg.lists_in(d, n["steps"], n["end"]):
            if ltag != tg.ABILITY_LIST:
                continue
            for k in range(count):
                e = at + 16 * k
                option, target = struct.unpack_from("<I", d, e)[0], d[e + 4]
                if option != tg.NO_SET and target != tg.NO_ABILITY:
                    out.append((option, target))
    return out


def merge_item_options(slots, pairs) -> None:
    """Append each item option to the slot whose row it targets (deduped, at most 16 per row)."""
    for s in slots:
        for option, target in pairs:
            text = f"{option:#010x}"
            if target == s["row"] and text not in s["options"] and len(s["options"]) < 16:
                s["options"].append(text)


def derive_item_stats(
    tg,
    curves: dict[int, list[list[float]]],
    slot_scales: dict[int, dict[int, float]],
    spec: str,
) -> dict[int, int] | None:
    """Compute Defense (1), Intellect (5), Discipline (6), Strength (7) for one equipped
    armor/ghost/artifact using stat-curves.json slot_weights and 0x80801787 grid stat records.
    Format: <eq_idx>:<grid>:<active_csv>:<roll8_hex>:<level>:<curve_offset>, an active entry being
    <node> or <node>=<state byte>.
    """
    parts = spec.split(":")
    if len(parts) < 6:
        return None
    eq_idx = int(parts[0], 0)
    grid = int(parts[1], 0)
    active = {int(x.partition("=")[0]) for x in parts[2].split(",") if x.strip()}
    states = parse_states(":".join(parts[1:]))
    roll_bytes = parse_roll_hex(parts[3])
    level = int(parts[4], 0)
    curve_off = int(parts[5], 0)
    eff_level = float(level) + max(-10.0, min(25.0, curve_off / 10.0))

    armor_slots = slot_scales.get(5, {})
    totals: dict[int, int] = {}
    # An entry the curves do not cover is not derived: the caller must not write stats from a
    # partial result.
    if eq_idx not in armor_slots or 1 not in curves:
        return None
    totals[1] = int(round(interp_curve(curves[1], eff_level)))

    if grid == 0xFFFF or not active:
        return totals

    _, d, nodes = tg.read_grid(grid)

    for n in nodes:
        s0, s1 = n["steps"], n["end"]
        stat_lists: list[list[tuple[int, int, float, float]]] = []
        for p in range(s0, s1 - 8, 4):
            t = struct.unpack_from("<I", d, p)[0]
            if t == TAG_STAT_LIST and p >= 8:
                cnt = int(struct.unpack_from("<Q", d, p - 8)[0])
                entries = []
                for k in range(cnt):
                    _, fmin, fmax, packed = struct.unpack_from("<IffI", d, p + 8 + k * 16)
                    entries.append((packed & 0xFF, (packed >> 8) & 0xFF, fmin, fmax))
                stat_lists.append(entries)

        step_idx = roll_step(n, roll_bytes, states)

        if n["index"] not in active or not stat_lists:
            continue
        chosen = stat_lists[step_idx] if step_idx < len(stat_lists) else stat_lists[0]
        for stat_idx, roll_slot, fmin, fmax in chosen:
            if stat_idx not in (5, 6, 7):
                continue
            scale = slot_scales.get(stat_idx, {}).get(eq_idx, 0.0)
            if scale <= 0.0:
                continue
            weight = (fmin + (fmax - fmin) * (roll_bytes[roll_slot] / 255.0)) if roll_slot < 8 else fmin
            budget = interp_curve(curves.get(stat_idx, []), eff_level) * scale
            val = int(round(budget * weight))
            totals[stat_idx] = totals.get(stat_idx, 0) + val

    return totals


def subclass_stats(tg, spec: str) -> dict[int, int]:
    """Armor (2), Agility (3), Recovery (4) from the subclass grid: each active node's 0x80801787
    entries for those keys add fmin (roll_slot 255, fmin == fmax == 1.0 in content), so +1 per node.
    """
    g, active, roll_bytes = parse_spec(spec)
    totals = {2: 0, 3: 0, 4: 0}
    if g == 0xFFFF or not active:
        return totals
    _, d, nodes = tg.read_grid(g)
    for n in nodes:
        s0, s1 = n["steps"], n["end"]
        stat_lists = []
        for p in range(s0, s1 - 8, 4):
            t = struct.unpack_from("<I", d, p)[0]
            if t == TAG_STAT_LIST and p >= 8:
                cnt = int(struct.unpack_from("<Q", d, p - 8)[0])
                stat_lists.append([struct.unpack_from("<IffI", d, p + 8 + k * 16) for k in range(cnt)])
        step_idx = roll_step(n, roll_bytes, parse_states(spec))
        if n["index"] not in active or not stat_lists:
            continue
        for _, fmin, fmax, packed in stat_lists[step_idx] if step_idx < len(stat_lists) else stat_lists[0]:
            key, roll_slot = packed & 0xFF, (packed >> 8) & 0xFF
            if key in totals:
                weight = fmin + (fmax - fmin) * (roll_bytes[roll_slot] / 255.0) if roll_slot < 8 else fmin
                totals[key] += int(round(weight))
    return totals


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--subclass", default=None)
    ap.add_argument("--primary", default=None)
    ap.add_argument("--special", default=None)
    ap.add_argument("--heavy", default=None)
    ap.add_argument("--item", action="append", default=[])
    ap.add_argument("--stat-item", action="append", default=[])
    ap.add_argument("--armor-ability-options", action="store_true")
    args = ap.parse_args()

    tg = load_talent_grid()
    curves, slot_scales = load_stat_curves()
    slots = None
    char_perks_raw: list[int] = []

    if args.subclass:
        g, active, _ = parse_spec(args.subclass)
        # A known grid with no active nodes still replaces the previous subclass's rows.
        if g != 0xFFFF:
            res = tg.abilities(g, active)
            slots = res["slots"]
            char_perks_raw.extend(perks_for_spec(tg, args.subclass, 32))

    for spec in args.item:
        char_perks_raw.extend(perks_for_spec(tg, spec, 32))
        if slots is not None and args.armor_ability_options:
            merge_item_options(slots, ability_options_for_spec(tg, spec))

    char_stats: dict[str, int] = {}
    derived_items: list[int] = []
    if args.stat_item:
        agg: dict[int, int] = {1: 0, 5: 0, 6: 0, 7: 0}
        for spec in args.stat_item:
            got = derive_item_stats(tg, curves, slot_scales, spec)
            if got is None:
                continue
            derived_items.append(int(spec.split(":")[0], 0))
            for k, v in got.items():
                agg[k] = agg.get(k, 0) + v
        if args.subclass:
            agg.update(subclass_stats(tg, args.subclass))
        char_stats = {str(k): int(v) for k, v in agg.items()}

    out = {
        "ok": True,
        "slots": slots,
        "char_perks": dedup_perks(char_perks_raw, 32),
        # A weapon table is reported only for a weapon that was passed in (null otherwise), so the
        # caller can tell "empty table" from "not asked".
        "primary_perks": perks_for_spec(tg, args.primary, 16) if args.primary else None,
        "special_perks": perks_for_spec(tg, args.special, 16) if args.special else None,
        "heavy_perks": perks_for_spec(tg, args.heavy, 16) if args.heavy else None,
        "char_stats": char_stats,
        # Equipment indices whose stats were derived in full; the caller writes stats only when it
        # covers every armor entry it passed.
        "derived_items": derived_items,
    }
    print(json.dumps(out))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"rebuild_perks: {exc}", file=sys.stderr)
        sys.exit(1)
