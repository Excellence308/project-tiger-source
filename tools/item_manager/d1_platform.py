# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The stored Guardian in the shape of the original Destiny 1 web service, so a page written for that
service (TIM, tools/tim/) can show and change it.

`m` is the running item_manager module: its item table, store reader, codec and equip checks are the
only source of items and the only way to change them. Nothing here gives or deletes an item."""
import base64
import gzip
import json
import os
import re
import struct
import time

# Error codes of the original service (bungie-api-ts PlatformErrorCodes): the page shows Message with them.
SUCCESS = 1
ITEM_NOT_FOUND = 1623
ACTION_FORBIDDEN = 1641
NOT_AVAILABLE = 1664

MEMBERSHIP_TYPE = 2  # the service's PlayStation platform number; the game here is the PS4 build
VAULT = {0x16: 4046403665, 0x17: 138197802, 0x18: 3003523923}  # account bucket -> the vault bucket hash (responder store.rs VAULT_*)
MARK_SLOTS, ACCOUNT_SLOTS = (278, 279), (308, 309, 310)  # currencies: character profile slots, account slots
LOCK_AT = 0x18  # profile slot entry: bit 0 is the lock (responder vendor.rs refuses to dismantle it)
ATTACK_STAT = 368428387  # the primary stat of weapons: only their other stats are the same for every copy
LIGHT_STAT = 2391494160  # listed at 0 among a definition's stats: the copy's own number is its primary stat
ROLL_AT, ROLL_BYTES, NODES_AT, NODE_COUNT = 0x7E, 8, 0x5A, 36


def answer(data):
    return {"Response": data, "ErrorCode": SUCCESS, "ThrottleSeconds": 0, "ErrorStatus": "Success", "Message": "Ok", "MessageData": {}}


def failure(message, code=NOT_AVAILABLE):
    return {"ErrorCode": code, "ThrottleSeconds": 0, "ErrorStatus": "DestinyItemManagerRefused", "Message": message, "MessageData": {}}


# ── tables ──────────────────────────────────────────────────────────────────────────────────
_TABLES = {}


def tables(m):
    """The public definitions (manifest) and the game's bucket and progression numbers."""
    if m.MANIFEST not in _TABLES:
        try:
            with gzip.open(os.path.join(m.MANIFEST, "d1-manifest-base.json.gz")) as f:
                base = json.load(f)
        except (OSError, ValueError, EOFError):
            raise m.Refused("the item names are not downloaded yet (open the item manager's first page)")
        buckets = {}
        with open(os.path.join(m.SOCIAL, "buckets.tsv"), encoding="utf-8") as f:
            for line in f:
                p = line.rstrip("\n").split("\t")
                if len(p) > 2 and p[0].isdigit():
                    buckets[int(p[0])] = int(p[1])
        progressions = {}
        with open(os.path.join(m.FIXTURES, "progression", "progression-index.tsv"), encoding="utf-8") as f:
            for line in f:
                p = line.split()
                if len(p) == 2 and p[0].isdigit():
                    progressions[int(p[0])] = int(p[1])
        with open(os.path.join(m.FIXTURES, "items", "stat-curves.json"), encoding="utf-8") as f:
            curves = {c["hash"]: c for c in json.load(f)["data"]}
        _TABLES[m.MANIFEST] = {"base": base, "buckets": buckets, "progressions": progressions, "curves": curves}
    return _TABLES[m.MANIFEST]


def definition(t, table, key):
    return t["base"].get(table, {}).get(str(key)) or {}


def interpolate(points, x):
    if x <= points[0][0]:
        return points[0][1]
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        if x <= x1:
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
    return points[-1][1]


def primary_stat(t, stat_hash, element):
    """Attack / Defense of this copy: the game's curve at its level plus its quality offset (+0x20).
    shortcut: the quality an active "Upgrade Damage/Defense" node adds is left out (those nodes are off on
    everything this tool gives or dresses); add it if a page shows less than the game does."""
    curve = t["curves"].get(stat_hash)
    if not curve or not curve["points"]:
        return None
    level = struct.unpack_from("<i", element, 0x18)[0]
    if curve["quality_points"]:
        level += interpolate(curve["quality_points"], struct.unpack_from("<h", element, 0x20)[0])
    return {"statHash": stat_hash, "value": int(round(interpolate(curve["points"], level))), "maximumValue": 0}


def steps_reached(progression_def, xp):
    """(level, xp into it, xp the next one takes) along a progression's steps."""
    steps = [s.get("progressTotal", 0) for s in progression_def.get("steps", [])]
    level, total = 0, 0
    for need in steps:
        if xp < total + need:
            return level, xp - total, need
        total += need
        level += 1
    return level, 0, steps[-1] if steps else 0


def progress(progression_hash, progression_def, xp):
    level, into, need = steps_reached(progression_def, xp)
    return {"progressionHash": progression_hash, "currentProgress": xp, "level": level, "step": 0,
            "progressToNextLevel": into, "nextLevelAt": need, "dailyProgress": 0, "weeklyProgress": 0}


def talent(t, item_def, element):
    """(talentGridHash, nodes, progression, damageTypeHash) of one copy. A random node's option is the roll
    byte modulo its option count; which of the 8 bytes belongs to which node is not known, so with bytes
    that differ the node is left out (stepIndex -1) rather than shown with a perk it may not have."""
    grid_hash = item_def.get("talentGridHash") or 0
    grid = definition(t, "DestinyTalentGridDefinition", grid_hash)
    if element is None or not grid or struct.unpack_from("<H", element, 0x58)[0] == 0xFFFF:
        return grid_hash, [], None, 0
    rolls = element[ROLL_AT:ROLL_AT + ROLL_BYTES]
    nodes, damage = [], 0
    for i, n in enumerate(grid.get("nodes", [])):
        steps = n.get("steps") or []
        index = n.get("nodeIndex", i)
        step = 0
        if n.get("isRandom") and len(steps) > 1:
            step = rolls[0] % len(steps) if len(set(rolls)) == 1 else -1
        active = 0 <= index < NODE_COUNT and element[NODES_AT + index] != 0
        if active and 0 <= step < len(steps):
            damage = steps[step].get("damageTypeHash") or damage
        nodes.append({"nodeHash": i, "stepIndex": step, "isActivated": active, "state": 0, "hidden": n.get("column", -1) < 0})
    prog_hash = grid.get("progressionHash") or 0
    prog = definition(t, "DestinyProgressionDefinition", prog_hash)
    xp = struct.unpack_from("<I", element, 0x38)[0]
    return grid_hash, nodes, progress(prog_hash, prog, xp) if prog else None, damage


def item_row(m, t, content, soid, quantity, element, equipped=False, vault=False, locked=False, can_equip=False):
    """One item as the service lists it, or None for an entry with no public hash."""
    known = m.ITEMS.get(content, {})
    if not known.get("hash"):
        return None
    item_hash = int(known["hash"], 16)
    d = definition(t, "DestinyInventoryItemDefinition", item_hash)
    grid_hash, nodes, progression, damage_hash = talent(t, d, element)
    if not damage_hash:
        kinds = [k for k in d.get("damageTypes") or [] if k]
        if kinds:
            damage_hash = next((int(h) for h, x in t["base"].get("DestinyDamageTypeDefinition", {}).items() if x.get("enumValue") == kinds[0]), 0)
    damage = definition(t, "DestinyDamageTypeDefinition", damage_hash).get("enumValue", 0)
    primary = primary_stat(t, d.get("primaryBaseStatHash"), element) if element is not None else None
    stats = []
    if primary and primary["statHash"] == ATTACK_STAT:
        # A weapon's base stats are its definition's. Armour's Intellect / Discipline / Strength are rolled per
        # copy and not derived here, so none are claimed.
        stats = [{"statHash": s["statHash"], "value": s.get("value", 0), "maximumValue": 100}
                 for s in (d.get("stats") or {}).values() if s["statHash"] not in (ATTACK_STAT, LIGHT_STAT)]
    row = {"itemHash": item_hash, "itemInstanceId": str(soid) if soid else "0", "isEquipped": equipped,
           "stackSize": max(1, quantity), "location": 2 if vault else 1, "bindStatus": 0, "itemLevel": 0, "qualityLevel": 0,
           "stats": stats, "canEquip": can_equip, "equipRequiredLevel": 0, "unlockFlagHashRequiredToEquip": 0,
           "cannotEquipReason": 0, "damageType": damage, "damageTypeHash": damage_hash, "damageTypeNodeIndex": -1,
           "damageTypeStepIndex": -1, "talentGridHash": grid_hash, "nodes": nodes, "perks": [], "useCustomDyes": False,
           "isEquipment": bool(known.get("equippable")), "isGridComplete": False,
           "transferStatus": (2 if d.get("nonTransferrable") else 1 if equipped else 0),
           "locked": locked, "lockable": bool(soid and known.get("equippable") and not vault), "objectives": [], "state": 1 if locked else 0}
    if primary:
        row["primaryStat"] = primary
    if progression:
        row["progression"] = progression
    return row


# ── reading the store ───────────────────────────────────────────────────────────────────────
def character_of(m, rec, key):
    c = rec.get("characters", {}).get(key)
    if not c:
        raise m.Refused("no such character")
    if not c.get("profile"):
        raise m.Refused("the store has no profile for that character yet: sign in first")
    return c, m.decode(m.PROFILE_TAG, base64.b64decode(c["profile"]), "profile", m.PROFILE_BYTES)


def element_lookup(m, rec):
    """Look up instances for one response. Vault items stay under the character that held them."""
    def stored_items():
        for c in rec.get("characters", {}).values():
            yield from c.get("items", [])

    remaining = stored_items()
    first = {}

    def element_of(soid):
        if not soid:
            return None
        # Resume the scan only as far as needed, keeping the first match across all characters.
        if soid not in first:
            for item in remaining:
                inst = int(item["soid"], 16)
                first.setdefault(inst, item)
                if inst == soid:
                    break
            else:
                return None
        try:
            return m.decode(m.ITEM_TAG, base64.b64decode(first[soid]["element"]), "item", m.ELEMENT_BYTES)
        except m.Refused:
            return None

    return element_of


def currencies(m, rec, obj):
    held = [m.entry(obj, s) for s in MARK_SLOTS]
    out = [(c, q) for c, _, q in held]
    slots = rec.get("account", {}).get("slots", {})
    out += [tuple(slots[str(s)]) for s in ACCOUNT_SLOTS if str(s) in slots]
    return [{"itemHash": int(m.ITEMS[c]["hash"], 16), "value": q} for c, q in out if m.ITEMS.get(c, {}).get("hash")]


def by_bucket(rows):
    """[(bucket hash, row)] -> [{bucketHash, items}]."""
    out = {}
    for bucket, row in rows:
        if row:
            out.setdefault(bucket, []).append(row)
    return [{"bucketHash": b, "items": items} for b, items in out.items()]


def character_inventory(m, rec, key):
    t = tables(m)
    _, obj = character_of(m, rec, key)
    element_of = element_lookup(m, rec)
    worn = set(m.equipped(obj)) - {0}
    mine = m.guardian_class(obj)
    equippable, other = [], []
    for bucket, (first, count, scope) in m.BUCKETS.items():
        if scope != 0 or bucket not in t["buckets"]:
            continue
        for slot in range(first, first + count):
            content, inst, qty = m.entry(obj, slot)
            if content == 0xFFFF:
                continue
            try:
                m.check_equip(obj, slot, mine)
                can = True
            except m.Refused:
                can = False
            locked = bool(obj[m.SLOTS + 32 * slot + LOCK_AT] & 1)
            row = item_row(m, t, content, inst, qty, element_of(inst),
                           equipped=inst in worn, locked=locked, can_equip=can)
            (equippable if bucket in m.EQUIP_INDEX else other).append((t["buckets"][bucket], row))
    return {"buckets": {"Invisible": [], "Item": by_bucket(other), "Equippable": by_bucket(equippable)},
            "currencies": currencies(m, rec, obj)}


def vault(m, rec):
    t = tables(m)
    account = rec.get("account", {})
    slots, instances = account.get("slots", {}), account.get("slot_instances", {})
    element_of = element_lookup(m, rec)
    rows = []
    for bucket, bucket_hash in VAULT.items():
        first, count, _ = m.BUCKETS[bucket]
        for slot in range(first, first + count):
            held = slots.get(str(slot))
            if not held or held[0] == 0xFFFF:
                continue
            inst = int(instances.get(str(slot), 0))
            rows.append((bucket_hash, item_row(m, t, held[0], inst, held[1], element_of(inst), vault=True)))
    return {"buckets": by_bucket(rows)}


def class_hashes(t, table, type_field, hash_field):
    return {x[type_field]: x[hash_field] for x in t["base"].get(table, {}).values() if type_field in x}


def account(m, membership_id):
    t = tables(m)
    rec = m.read_store()
    classes = class_hashes(t, "DestinyClassDefinition", "classType", "classHash")
    races = class_hashes(t, "DestinyRaceDefinition", "raceType", "raceHash")
    on = m.signed_in()
    out, coins = [], []
    for row in m.characters()["characters"]:
        try:
            c, obj = character_of(m, rec, row["key"])
        except m.Refused:
            continue
        cls = row.get("cls") if row.get("cls") in m.CLASS_NAMES else m.guardian_class(obj)
        if cls not in m.CLASS_NAMES:
            continue
        class_type = m.CLASS_NAMES.index(cls)
        race_type = next((k for k, v in m.RACES.items() if v == row.get("race")), 0)
        emblem = m.ITEMS.get(row.get("emblem"), {})
        emblem_def = definition(t, "DestinyInventoryItemDefinition", int(emblem.get("hash") or "0", 16))
        level = row.get("level") or 0
        current = row["key"].lower() == on
        out.append({
            "characterBase": {
                "membershipId": membership_id, "membershipType": MEMBERSHIP_TYPE, "characterId": row["key"],
                # The page marks the most recently played one as current: the signed-in Guardian.
                "dateLastPlayed": "2000-01-02T00:00:00Z" if current else "2000-01-01T00:00:00Z",
                "powerLevel": row.get("light") or 0, "classHash": classes.get(class_type, 0), "raceHash": races.get(race_type, 0),
                "genderHash": 0, "genderType": 1 if row.get("gender") == "Female" else 0, "classType": class_type, "stats": {}},
            "levelProgression": {"level": level, "currentProgress": 0, "progressToNextLevel": 0, "nextLevelAt": 0, "step": 0,
                                 "progressionHash": 0, "dailyProgress": 0, "weeklyProgress": 0},
            "characterLevel": level, "baseCharacterLevel": level, "percentToNextLevel": 0, "isPrestigeLevel": False,
            "emblemHash": int(emblem.get("hash") or "0", 16),
            "emblemPath": emblem_def.get("icon", ""), "backgroundPath": emblem_def.get("secondaryIcon", "")})
        if current or not coins:
            coins = currencies(m, rec, obj)
    if not out:
        raise m.Refused("the store has no Guardian with a profile yet: sign in to the game once first")
    return {"membershipId": membership_id, "membershipType": MEMBERSHIP_TYPE, "characters": out,
            "inventory": {"buckets": {"Invisible": [], "Item": [], "Currency": []}, "currencies": coins},
            "grimoireScore": sum(rec.get("account", {}).get("grimoire", {}).values()), "vendorReceipts": [], "versions": 0}


def progression(m, rec, key):
    import dress_guardian as d
    t = tables(m)
    _, obj = character_of(m, rec, key)
    rows = []
    for k in range(struct.unpack_from("<I", obj, d.PROG_COUNT)[0] & 0x7F):
        at = d.PROG_AT + d.PROG_STRIDE * k
        prog_hash = t["progressions"].get(struct.unpack_from("<H", obj, at + 12)[0])
        prog = prog_hash and definition(t, "DestinyProgressionDefinition", prog_hash)
        if prog:
            rows.append(progress(prog_hash, prog, struct.unpack_from("<I", obj, at)[0]))
    level = next((r for r in rows if r["progressionHash"] == t["progressions"].get(d.LEVEL_PROGRESSION)), None) or progress(0, {}, 0)
    return {"progressions": rows, "levelProgression": level, "baseCharacterLevel": level["level"],
            "isPrestigeLevel": False, "factionProgressionHash": 0, "percentToNextLevel": 0}


NO_ADVISORS = {"activities": {}, "activityCategories": {}, "bounties": {}, "quests": {}, "progressions": {}, "recordBooks": {}}

_PREFIX = "/D1/Platform/Destiny/"
_ACCOUNT = re.compile(r"\d+/Account/([A-Za-z0-9_-]{1,32})/(?:Character/([A-Za-z0-9_.-]{1,64})/(Inventory|Progression|Advisors/V2)/)?")


def handles(path):
    return path.startswith("/D1/Platform/")


def get(m, path):
    """The answer for one GET under /D1/Platform/ (the caller holds m.LOCK)."""
    path = path.split("?", 1)[0]
    rest = path[len(_PREFIX):] if path.startswith(_PREFIX) else ""
    try:
        match = _ACCOUNT.fullmatch(rest)
        if match:
            membership, key, what = match.groups()
            if not key:
                return answer({"data": account(m, membership)})
            if what == "Inventory":
                return answer({"data": character_inventory(m, m.read_store(), key)})
            if what == "Progression":
                return answer({"data": progression(m, m.read_store(), key)})
            return answer({"data": NO_ADVISORS})
        if re.fullmatch(r"\d+/MyAccount/Vault/", rest):
            return answer({"data": vault(m, m.read_store())})
        return failure("Not available on this server.")
    except m.Refused as e:
        return failure(m._say(e), ITEM_NOT_FOUND)


# ── changes ─────────────────────────────────────────────────────────────────────────────────
def _text(body, name):
    value = body.get(name)
    if not isinstance(value, str) or len(value) > 64:
        raise ValueError(name)
    return value


def find_slot(m, key, item_id):
    _, obj = character_of(m, m.read_store(), key)
    slot = m.instance_slot(obj, int(item_id)) if item_id.isdigit() and int(item_id) else None
    if slot is None or m.bucket_of_slot(slot) is None:
        raise m.Refused("that item is not on this Guardian (an item in the vault: take it out first)")
    return obj, slot


def equip_one(m, key, item_id):
    _, slot = find_slot(m, key, item_id)
    out = m.audited("equip", m._audit_slot_item(slot), m.equip, slot)
    if not out.get("ok"):
        raise m.Refused(out.get("error") or "not equipped")


def set_lock(m, key, item_id, state):
    rec = m.read_store()
    signed_in(m, rec)
    obj, slot = find_slot(m, key, item_id)
    at = m.SLOTS + 32 * slot + LOCK_AT
    obj[at] = (obj[at] & ~1) | int(state)

    def apply():
        m.backup_store("pre-lock")
        return m.push(obj, None, "item locked" if state else "item unlocked")
    m.audited("lock" if state else "unlock", m._audit_slot_item(slot), apply)


def signed_in(m, rec):
    """Refuses a change to a Guardian that is not the one in the game, or when nobody is."""
    m.require_signed_in(rec)
    if not m.signed_in():
        raise m.Refused("no Guardian is signed in to the game")


def stored(m, rec, inst, content):
    """How many of an item the account's vault holds: 1 or 0 for one copy, the sum for a stack."""
    account = rec.get("account", {})
    slots, instances = account.get("slots", {}), account.get("slot_instances", {})
    total = 0
    for bucket in VAULT:
        first, count, _ = m.BUCKETS[bucket]
        for slot in map(str, range(first, first + count)):
            held = slots.get(slot)
            if held and held[0] != 0xFFFF and (int(instances.get(slot, 0)) == inst if inst else held[0] == content):
                total += 1 if inst else held[1]
    return total


def transfer(m, item_id, body):
    """Between the signed-in Guardian and the vault, by the store's own command: the game's server applies its rules
    (room, equipped, not transferable) and tells the game. Done only once the store shows it."""
    to_vault = body.get("transferToVault")
    if not isinstance(to_vault, bool) or not item_id.isdigit():
        raise ValueError("transfer")
    inst, content = int(item_id), 0
    what, quantity = f"{inst:#x}", 1
    if not inst:
        item_hash, quantity = body.get("itemReferenceHash"), body.get("stackSize", 1)
        if type(item_hash) is not int or type(quantity) is not int or not 1 <= quantity <= 0xFFFFFF:
            raise ValueError("stack")
        content = next((c for c, x in m.ITEMS.items() if x.get("hash") and int(x["hash"], 16) == item_hash), None)
        if content is None:
            raise m.Refused("no such item")
        what = str(content)
    signed_in(m, m.read_store())
    left = quantity
    while left > 0:  # one command moves from one stack at most
        for _ in range(20 if left < quantity else 1):  # our own move before this one reaches the game within seconds
            waiting = os.path.exists(m._push_path() or "")
            if not waiting:
                break
            time.sleep(0.5)
        if waiting:  # it still has the item where it was: the game would get it twice, or lose it
            raise m.Refused("the last change is still waiting for the game. Try again in a moment" if left == quantity else
                            f"{quantity - left} of {quantity} were moved, then the game stopped taking changes. Try the rest again in a moment")
        before = stored(m, m.read_store(), inst, content)
        command = f"transfer {what} {'to-vault' if to_vault else 'from-vault'}{'' if inst else f' {left}'}"
        m.control(command)
        for _ in range(40):
            moved = (stored(m, m.read_store(), inst, content) - before) * (1 if to_vault else -1)
            if moved > 0:
                break
            time.sleep(0.25)
        else:
            if m.withdraw(command):
                raise m.Refused(f"the game's server did not answer; {quantity - left} of {quantity} were moved")
            raise m.Refused(f"only {quantity - left} of {quantity} were moved so far: no more here, no room there, or the server is slow" if left < quantity else
                            "not moved so far: no room there, the item is equipped or cannot be moved, or the server is slow. Look again in a moment")
        left -= moved


def post(m, path, body):
    """The answer for one POST under /D1/Platform/ (the caller holds m.LOCK and has checked Host and Origin)."""
    action = path.split("?", 1)[0][len(_PREFIX):].rstrip("/") if path.startswith(_PREFIX) else ""
    if action not in ("EquipItem", "EquipItems", "SetLockState", "TransferItem"):
        return failure("Not available on this server.")
    selected = m.SELECTED["key"]
    try:
        if not isinstance(body, dict):
            raise ValueError("body")
        key = _text(body, "characterId")
        if key not in m.read_store().get("characters", {}):
            raise m.Refused("no such character")
        m.SELECTED["key"] = key  # the tool's own paths act on the selected Guardian, and only on the signed-in one
        if action == "EquipItem":
            equip_one(m, key, _text(body, "itemId"))
            return answer(0)
        if action == "TransferItem":
            item_id = _text(body, "itemId")
            m.audited("transfer", f"item:{item_id} hash:{body.get('itemReferenceHash')}", transfer, m, item_id, body)
            return answer(0)
        if action == "SetLockState":
            if not isinstance(body.get("state"), bool):
                raise ValueError("state")
            set_lock(m, key, _text(body, "itemId"), body["state"])
            return answer(0)
        ids = body.get("itemIds")
        if not isinstance(ids, list) or len(ids) > 20 or not all(isinstance(i, str) and len(i) <= 24 for i in ids):
            raise ValueError("itemIds")
        results = []
        for item_id in ids:
            try:
                equip_one(m, key, item_id)
                results.append({"itemInstanceId": item_id, "equipStatus": SUCCESS})
            except m.Refused:
                results.append({"itemInstanceId": item_id, "equipStatus": ACTION_FORBIDDEN})
        return answer({"equipResults": results})
    except m.Refused as e:
        return failure(m._say(e), ACTION_FORBIDDEN)
    except ValueError:
        return failure("bad request", ACTION_FORBIDDEN)
    finally:
        m.SELECTED["key"] = selected
