# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/item_manager/d1_platform.py: the stored Guardian in the original service's answer shape.

Offline, with a made-up Guardian and made-up definitions; the codec is replaced by "the stored bytes are
the object", so no game file, oracle or network is needed."""
import base64
import gzip
import http.client
import importlib.util
import json
import struct
import sys
import tempfile
import threading
import time
import unittest
from http.server import ThreadingHTTPServer
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[1]
TOOL = REPO / "tools" / "item_manager"
ATTACK, DEFENSE, IMPACT, INTELLECT = 368428387, 3897883278, 4043523819, 144602215
RIFLE, OTHER_RIFLE, HELMET, EMBLEM = 1001, 1002, 1003, 1004  # made-up item hashes
CHARACTER = "0xd100000000000011"
WORN, SPARE, STORED = 0x501, 0x502, 0x503
# The fields the page's store builder reads from an item (d1-store-factory.ts / d1-item-factory.ts).
ITEM_FIELDS = {"itemHash", "itemInstanceId", "isEquipped", "stackSize", "location", "stats", "canEquip", "equipRequiredLevel",
               "damageTypeHash", "talentGridHash", "nodes", "isEquipment", "isGridComplete", "transferStatus", "locked",
               "lockable", "objectives", "state"}


def load():
    spec = importlib.util.spec_from_file_location("item_manager", TOOL / "item_manager.py")
    mod = importlib.util.module_from_spec(spec)
    sys.modules["item_manager"] = mod  # dress_guardian imports it by name
    spec.loader.exec_module(mod)
    return mod


def definitions(folder):
    def item(bucket, primary, stats=(), grid=0):
        return {"bucketTypeHash": bucket, "primaryBaseStatHash": primary, "talentGridHash": grid, "icon": "/common/destiny_content/icons/x.png",
                "stats": {str(h): {"statHash": h, "value": v} for h, v in stats}}
    step = lambda perk: {"nodeStepHash": perk}
    base = {
        "DestinyInventoryItemDefinition": {
            str(RIFLE): item(1498876634, ATTACK, [(ATTACK, 1), (IMPACT, 44)], grid=7),
            str(OTHER_RIFLE): item(1498876634, ATTACK, [(IMPACT, 30)]),
            str(HELMET): item(3448274439, DEFENSE, [(INTELLECT, 15)]),
            str(EMBLEM): item(4274335291, 0)},
        "DestinyTalentGridDefinition": {"7": {"progressionHash": 9, "nodes": [
            {"nodeIndex": 0, "column": 0, "steps": [step(1)]},
            {"nodeIndex": 1, "column": 1, "isRandom": True, "steps": [step(2), step(3), step(4)]}]}},
        "DestinyProgressionDefinition": {"9": {"steps": [{"progressTotal": 0}, {"progressTotal": 100}]}},
        "DestinyClassDefinition": {"1": {"classHash": 11, "classType": 1}},
        "DestinyRaceDefinition": {"2": {"raceHash": 22, "raceType": 2}},
    }
    with gzip.open(Path(folder) / "d1-manifest-base.json.gz", "wt") as f:
        json.dump(base, f)


def element(rolls=0):
    e = bytearray(184)
    struct.pack_into("<i", e, 0x18, 60)
    struct.pack_into("<I", e, 0x38, 50)
    struct.pack_into("<H", e, 0x58, 3)
    e[0x5A] = e[0x5B] = 1
    e[0x7E:0x86] = bytes([rolls]) * 8
    return base64.b64encode(bytes(e)).decode()


def profile():
    obj = bytearray(29560)
    for s in range(340):
        struct.pack_into("<H", obj, 0x38 + 32 * s, 0xFFFF)
    for slot, content, soid in ((93, 1, WORN), (94, 2, SPARE), (43, 3, 0x504)):
        struct.pack_into("<H", obj, 0x38 + 32 * slot, content)
        struct.pack_into("<Q", obj, 0x38 + 32 * slot + 8, soid)
    struct.pack_into("<Q", obj, 0x2B80 + 8 * 6, WORN)
    return base64.b64encode(bytes(obj)).decode()


class PlatformTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        tmp = Path(self.tmp.name)
        definitions(tmp)
        store = tmp / "store"
        store.mkdir()
        record = {"characters": {CHARACTER: {"profile": profile(), "items": [
                      {"soid": f"{WORN:#x}", "element": element()}, {"soid": f"{STORED:#x}", "element": element()}]}},
                  "account": {"slots": {"200": [2, 1]}, "slot_instances": {"200": STORED}}}
        (store / "account-made-up.json").write_text(json.dumps(record))
        self.m = m = load()
        kinds = {1: (RIFLE, 2, "Primary Weapons"), 2: (OTHER_RIFLE, 2, "Primary Weapons"), 3: (HELMET, 7, "Helmet")}
        m.ITEMS.update({c: {"content": c, "hash": f"{h:#x}", "name": f"Made-up {c}", "bucket": b, "slot": s, "tier": 4,
                            "cls": "Any", "equippable": True} for c, (h, b, s) in kinds.items()})
        self.push = tmp / "push.bin"
        for name, value in {"MANIFEST": str(tmp), "STORE_DIR": str(store), "DATA": str(tmp / "data"), "WORK": str(tmp),
                            "BACKUPS": str(tmp / "backups"), "STATE": str(tmp / "state.json"), "PUSH": str(self.push),
                            "CONTROL": str(tmp / "control.txt")}.items():
            setattr(m, name, value)
        patches = {"_store_dir": lambda: str(store), "_push_path": lambda: str(self.push), "_state_path": lambda: str(tmp / "state.json"),
                   "decode": lambda tag, payload, name, size: bytearray(payload), "encode": lambda tag, obj, name: bytes(obj),
                   "responder_running": lambda: True, "session_has_store": lambda: True,
                   "characters": lambda: {"characters": [{"key": CHARACTER, "cls": "Hunter", "race": "Exo", "gender": "Female",
                                                          "level": 40, "light": 400, "emblem": 4}]}}
        for name, value in patches.items():
            setattr(m, name, value)
        (tmp / "state.json").write_text(json.dumps({"character": CHARACTER}))
        self.p = m.d1_platform
        server = ThreadingHTTPServer(("127.0.0.1", 0), m.Handler)
        m.PORT = self.port = server.server_address[1]
        threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)

    def call(self, path, body=None, headers=None):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=30)
        self.addCleanup(c.close)
        c.request("GET" if body is None else "POST", path, None if body is None else json.dumps(body),
                  dict({"Content-Type": "application/json"}, **(headers or {})))
        r = c.getresponse()
        return r.status, json.loads(r.read())

    def responder(self):
        """Takes the pushed profile, as the game's server does, and keeps it."""
        taken = []

        def take():
            for _ in range(200):
                if self.push.exists():
                    try:
                        taken.append(self.push.read_bytes())
                        self.push.unlink()
                        return
                    except OSError:
                        pass
                time.sleep(0.05)
        t = threading.Thread(target=take, daemon=True)
        t.start()
        return t, taken

    ACCOUNT = "/D1/Platform/Destiny/2/Account/1/"

    def test_answers_have_the_fields_the_page_reads(self):
        status, account = self.call(self.ACCOUNT)
        self.assertEqual((status, account["ErrorCode"]), (200, 1))
        data = account["Response"]["data"]
        base = data["characters"][0]["characterBase"]
        self.assertEqual((base["characterId"], base["classHash"], base["raceHash"], base["genderType"], base["powerLevel"]),
                         (CHARACTER, 11, 22, 1, 400))
        self.assertIn("currencies", data["inventory"])

        inventory = self.call(self.ACCOUNT + f"Character/{CHARACTER}/Inventory/")[1]["Response"]["data"]
        items = {i["itemInstanceId"]: i for buckets in inventory["buckets"].values() for b in buckets for i in b["items"]}
        self.assertEqual(set(items), {str(WORN), str(SPARE), str(0x504)})
        for i in items.values():
            self.assertLessEqual(ITEM_FIELDS, set(i))
        worn = items[str(WORN)]
        self.assertTrue(worn["isEquipped"])
        self.assertEqual(worn["primaryStat"], {"statHash": ATTACK, "value": 400, "maximumValue": 0})
        self.assertEqual(worn["stats"], [{"statHash": IMPACT, "value": 44, "maximumValue": 100}])
        self.assertEqual([(n["isActivated"], n["stepIndex"]) for n in worn["nodes"]], [(True, 0), (True, 0)])
        self.assertEqual((worn["progression"]["progressionHash"], worn["progression"]["level"]), (9, 1))
        self.assertEqual(items[str(0x504)]["stats"], [], "armour rolls are not derived, so none are claimed")

        vault = self.call("/D1/Platform/Destiny/2/MyAccount/Vault/")[1]["Response"]["data"]
        self.assertEqual([(b["bucketHash"], [i["itemInstanceId"] for i in b["items"]]) for b in vault["buckets"]],
                         [(4046403665, [str(STORED)])])
        self.assertEqual(self.call(self.ACCOUNT + f"Character/{CHARACTER}/Progression/")[1]["ErrorCode"], 1)
        self.assertEqual(self.call(self.ACCOUNT + f"Character/{CHARACTER}/Advisors/V2/")[1]["ErrorCode"], 1)

    def test_a_random_node_with_unknown_roll_is_left_out(self):
        t = self.p.tables(self.m)
        d = self.p.definition(t, "DestinyInventoryItemDefinition", RIFLE)
        e = bytearray(base64.b64decode(element()))
        e[0x7E] = 5
        self.assertEqual(self.p.talent(t, d, e)[1][1]["stepIndex"], -1)
        self.assertEqual(self.p.talent(t, d, bytearray(base64.b64decode(element(rolls=5))))[1][1]["stepIndex"], 2)

    def test_inventory_and_vault_scan_once_and_keep_the_first_copy_across_characters(self):
        visits = []

        class Items(list):
            def __iter__(self):
                for item in super().__iter__():
                    visits.append(item)
                    yield item

        rec = self.m.read_store()
        items = rec["characters"][CHARACTER]["items"]
        rec["characters"][CHARACTER]["items"] = Items(items)
        earlier = Items([{"soid": f"{WORN:016X}", "element": element(rolls=2)}, {"soid": "0x777"}])
        rec["characters"] = {"other": {"items": earlier}, **rec["characters"]}
        expected = earlier + items

        # The missing helmet exhausts the search before we need either rifle.
        inv = self.p.character_inventory(self.m, rec, CHARACTER)
        rows = {i["itemInstanceId"]: i for b in inv["buckets"]["Equippable"] for i in b["items"]}
        self.assertEqual(rows[str(WORN)]["nodes"][1]["stepIndex"], 2)
        self.assertNotIn("primaryStat", rows[str(SPARE)])
        self.assertEqual(visits, expected)

        visits.clear()
        rec["account"]["slots"].update({"201": [1, 1], "202": [2, 1]})
        rec["account"]["slot_instances"].update({"201": WORN, "202": SPARE})
        rows = self.p.vault(self.m, rec)["buckets"][0]["items"]
        self.assertEqual([i["itemInstanceId"] for i in rows], [str(STORED), str(WORN), str(SPARE)])
        self.assertEqual(rows[1]["nodes"][1]["stepIndex"], 2)
        self.assertNotIn("primaryStat", rows[2])
        self.assertEqual(visits, expected)

    def test_vault_skips_unneeded_records_and_uninstanced_slots(self):
        rec = self.m.read_store()
        items = rec["characters"][CHARACTER]["items"]
        items.append({})  # a search that found its match must not read this tail
        rec["account"]["slots"]["201"] = [2, 4]
        with mock.patch.object(self.m, "decode", wraps=self.m.decode) as decode:
            rows = self.p.vault(self.m, rec)["buckets"][0]["items"]
        self.assertIn("primaryStat", rows[0])
        self.assertEqual((rows[1]["itemInstanceId"], rows[1]["stackSize"]), ("0", 4))
        decode.assert_called_once()

    def test_vault_refused_first_copy_does_not_fall_back_or_survive_a_store_change(self):
        rec = self.m.read_store()
        rec["account"]["slots"]["200"] = [1, 1]
        rec["characters"]["other"] = {"items": [{"soid": hex(STORED), "element": element(rolls=2)}]}
        store = Path(self.m.store_file())

        def request():
            store.write_text(json.dumps(rec))
            status, out = self.call("/D1/Platform/Destiny/2/MyAccount/Vault/")
            self.assertEqual((status, out["ErrorCode"]), (200, self.p.SUCCESS))
            return out["Response"]["data"]["buckets"][0]["items"][0]

        with mock.patch.object(self.m, "decode", side_effect=self.m.Refused("bad item")) as decode:
            self.assertNotIn("primaryStat", request())
            decode.assert_called_once_with(self.m.ITEM_TAG, base64.b64decode(element()), "item", self.m.ELEMENT_BYTES)
        rec["characters"][CHARACTER]["items"][1]["element"] = element(rolls=1)
        self.assertEqual(request()["nodes"][1]["stepIndex"], 1)
        del rec["characters"][CHARACTER]
        self.assertEqual(request()["nodes"][1]["stepIndex"], 2)

    def test_equip_and_lock_go_through_the_profile_push(self):
        for path, body, at, want in (
                ("EquipItem", {"itemId": str(SPARE)}, 0x2B80 + 8 * 6, struct.pack("<Q", SPARE)),
                ("SetLockState", {"itemId": str(SPARE), "state": True}, 0x38 + 32 * 94 + 0x18, b"\x01")):
            with self.subTest(path):
                thread, taken = self.responder()
                status, out = self.call(f"/D1/Platform/Destiny/{path}/", dict(body, characterId=CHARACTER, membershipType=2))
                thread.join(15)
                self.assertEqual((status, out["ErrorCode"]), (200, 1), out)
                self.assertEqual(taken[0][at:at + len(want)], want)
        self.assertIsNone(self.m.SELECTED["key"])

    def test_a_move_is_a_store_command_and_done_when_the_store_shows_it(self):
        control, store = Path(self.tmp.name) / "control.txt", Path(self.tmp.name) / "store" / "account-made-up.json"
        body = {"characterId": CHARACTER, "membershipType": 2, "itemId": str(SPARE), "itemReferenceHash": OTHER_RIFLE, "stackSize": 1}
        commands = []

        def transfer(*changes, **extra):
            # Simulate the responder at the point where control() waits for it.
            # No change means the server never takes the command. A no-op
            # change means it took the command without moving the item.
            pending = iter(changes)

            def take(_seconds):
                change = next(pending, None)
                if change is None:
                    return
                commands.append(control.read_text())
                control.unlink()
                record = json.loads(store.read_text())
                change(record["account"])
                store.with_suffix(".new").write_text(json.dumps(record))
                store.with_suffix(".new").replace(store)

            with mock.patch.object(self.m, "time", wraps=time) as clock, mock.patch.object(self.p, "time", wraps=time) as platform_clock:
                platform_clock.sleep.return_value = None
                clock.sleep.side_effect = take
                answer = self.call("/D1/Platform/Destiny/TransferItem/", dict(body, **extra))[1]
            self.assertIsNone(next(pending, None))
            return answer

        def into(a):
            a["slots"]["201"], a["slot_instances"]["201"] = [2, 1], SPARE

        def out(a):
            del a["slots"]["200"], a["slot_instances"]["200"]
        for change, extra in ((into, {"transferToVault": True}), (out, {"transferToVault": False, "itemId": str(STORED)}),
                              (lambda a: a["slots"].update({"60": [3, 2]}), {"transferToVault": True, "itemId": "0", "itemReferenceHash": HELMET, "stackSize": 2})):
            answer = transfer(change, **extra)
            self.assertEqual(answer["ErrorCode"], 1, answer)
        self.assertEqual(commands, ["transfer 0x502 to-vault\n", "transfer 0x503 from-vault\n", "transfer 3 to-vault 2\n"])
        # the server moves from one stack a time: the rest is asked for again, and what is not there is not reported as moved
        for changes, message in (((lambda a: a["slots"].update({"61": [3, 3]}), lambda a: a["slots"].update({"62": [3, 1]})), None),
                                 ((lambda a: a["slots"].update({"63": [3, 1]}), lambda a: None), "only 1 of 4")):
            del commands[:]
            answer = transfer(*changes, transferToVault=True, itemId="0", itemReferenceHash=HELMET, stackSize=4)
            self.assertEqual(commands, ["transfer 3 to-vault 4\n", f"transfer 3 to-vault {3 if message else 1}\n"])
            self.assertIn(message or "Ok", answer["Message"])
        # taken, but not done by the server: never reported as moved
        self.assertIn("not moved so far", transfer(lambda a: None, transferToVault=True, itemId=str(WORN))["Message"])
        # never read: our own line is taken back, the game's lines in the same file stay
        control = Path(self.tmp.name) / "control.txt"
        control.write_text("checkpoint 7\n")
        self.assertIn("did not answer", transfer(transferToVault=True)["Message"])
        self.assertEqual([f.name for f in Path(self.tmp.name).glob("control.*")], ["control.txt"])
        self.assertEqual(control.read_text(), "checkpoint 7\n")
        control.unlink()

    def test_refusals_change_nothing(self):
        body = {"characterId": CHARACTER, "membershipType": 2, "itemId": str(SPARE)}
        equip = "/D1/Platform/Destiny/EquipItem/"
        self.assertEqual(self.call(equip, body, {"Origin": "http://example.com"})[0], 403)
        self.assertEqual(self.call(equip, body, {"Host": "example.com"})[0], 403)
        self.assertEqual(self.call(self.ACCOUNT, headers={"Host": "example.com"})[0], 403)
        for bad in (dict(body), dict(body, transferToVault=1), dict(body, transferToVault=True, itemId="0"),
                    dict(body, transferToVault=True, itemId="0", itemReferenceHash=5, stackSize=1)):
            with self.subTest(transfer=bad):
                self.assertNotEqual(self.call("/D1/Platform/Destiny/TransferItem/", bad)[1]["ErrorCode"], 1)
        # an earlier change the game has not taken yet still has the item where it was
        self.push.write_bytes(b"waiting")
        self.assertIn("still waiting", self.call("/D1/Platform/Destiny/TransferItem/", dict(body, transferToVault=True))[1]["Message"])
        self.push.unlink()
        (Path(self.tmp.name) / "state.json").write_text("{}")
        self.assertIn("signed in", self.call("/D1/Platform/Destiny/TransferItem/", dict(body, transferToVault=True))[1]["Message"])
        (Path(self.tmp.name) / "state.json").write_text(json.dumps({"character": CHARACTER}))
        self.assertFalse((Path(self.tmp.name) / "control.txt").exists())
        for bad in (dict(body, itemId=str(STORED)), dict(body, characterId="nobody"), dict(body, itemId=5), []):
            with self.subTest(bad=bad):
                status, out = self.call(equip, bad)
                self.assertNotEqual(out.get("ErrorCode"), 1, out)
        (Path(self.tmp.name) / "state.json").write_text(json.dumps({"character": "0xd100000000000022"}))
        self.assertIn("signed in", self.call(equip, body)[1]["Message"])
        self.assertFalse(self.push.exists())

    def test_tim_that_is_not_built_opens_the_item_manager(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(self.m, "TIM_DIR", tmp):
            c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=30)
            self.addCleanup(c.close)
            c.request("GET", "/tim/")
            r = c.getresponse()
            self.assertEqual((r.status, r.headers["Location"]), (302, "/"))

    def test_hosted_needs_json(self):
        with mock.patch.object(self.m, "HOSTED", True):
            status, _ = self.call("/D1/Platform/Destiny/EquipItem/", {}, {"Content-Type": "text/plain"})
        self.assertEqual(status, 415)


class PageTests(unittest.TestCase):
    def test_page_files_stay_inside_the_folder(self):
        m = load()
        with tempfile.TemporaryDirectory() as tmp:
            m.TIM_DIR = tmp
            self.assertIsNone(m.tim_file("/tim/"), "nothing is built yet")
            (Path(tmp) / "index.html").write_text("page")
            file, kind, headers = m.tim_file("/tim/1/d1/inventory")
            self.assertEqual((Path(file).name, kind.split(";")[0]), ("index.html", "text/html"))
            self.assertIn("default-src 'self'", headers["Content-Security-Policy"])
            for bad in ("/tim/../item_manager.py", "/tim/..%2fx", "/tim/missing.js", "/timx"):
                self.assertIsNone(m.tim_file(bad), bad)
            self.assertTrue(m.tim_file("/data/d1/manifests/d1-manifest-strings-fr.json?v=1")[0].endswith("strings-en.json.gz"))


if __name__ == "__main__":
    unittest.main()
