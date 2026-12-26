# SPDX-License-Identifier: GPL-2.0-or-later
"""The item maker (lab/item-maker): what is picked on its page becomes what the server reads, and nothing else gets through."""
import http.client
import importlib.util
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import types
import unittest
from http.server import ThreadingHTTPServer
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'lab' / 'item-maker'))
import catalogue  # noqa: E402
import item_maker  # noqa: E402
import making  # noqa: E402

NONE = catalogue.NO_MODEL


def piece(content, name, slot, kind, models, dyes=(), locked=(), stats=(), ride=NONE):
    return {'content': content, 'hash': f'0x{content:08x}', 'name': name, 'type': kind, 'rarity': 'Legendary', 'cls': 'Any', 'icon': '', 'slot': slot,
            'models': list(models), 'object': ride, 'givable': True, 'dyes': list(dyes), 'locked': list(locked), 'stats': list(stats)}


GEAR = {g['content']: g for g in (
    piece(1, 'White Scout', 6, 'Scout Rifle', [10] * 3, [(5, 50), (6, 60)], stats=[(11, 0), (14, 40), (20, 20)]),
    piece(2, 'Red Scout', 6, 'Scout Rifle', [11] * 3, [(5, 51), (6, 61)], stats=[(14, 90)]),
    piece(3, 'A Hand Cannon', 6, 'Hand Cannon', [12] * 3, [(5, 52), (6, 62)], stats=[(20, 99)]),
    piece(4, 'Hunter Helm', 1, 'Helmet', [NONE, 13, NONE], [(0, 1), (1, 2), (2, 3)], locked=[(2, 3)]),
    piece(5, 'Titan Helm', 1, 'Helmet', [14, NONE, NONE], [(0, 4), (1, 5), (2, 6)]),
    piece(6, 'Another Hunter Helm', 1, 'Helmet', [NONE, 15, NONE], [(0, 7), (1, 8), (2, 9)]),
    piece(7, 'A Shader', 13, 'Armor Shader', [NONE] * 3, [(0, 70), (1, 71), (2, 72)]),
    piece(8, 'Another Shader', 13, 'Armor Shader', [NONE] * 3, [(0, 80), (2, 82), (1, 81)]),
    piece(20, 'Slow Sparrow', 10, 'Vehicle', [NONE] * 3, [(14, 200)], stats=[(9, 132)], ride=41),
    piece(21, 'Fast Sparrow', 10, 'Vehicle', [NONE] * 3, [(14, 210)], stats=[(9, 160)], ride=207),
    piece(22, 'No Sparrow', 10, 'Vehicle', [NONE] * 3, [(14, 220)]))}
PERKS = {p['id']: p for p in (
    {'id': 'wolf', 'where': 'gun', 'name': 'Wolfpack', 'perks': [436], 'options': []},
    {'id': 'jump', 'where': 'worn', 'name': 'Jump', 'perks': [104], 'options': [[11, 255]]},
    {'id': 'big', 'where': 'gun', 'name': 'Big', 'perks': [1, 2, 3, 4, 5, 6, 7, 8, 9], 'options': []})}
HUNTER = 1
MOST = catalogue.limits(GEAR.values())


def made(**pick):
    return making.compile_item(GEAR, PERKS, MOST, pick, HUNTER)


class Making(unittest.TestCase):
    def test_a_gun_with_a_look_perks_and_stats(self):
        got = made(base=1, look=2, perks=['wolf', 'jump', 'jump'], stats={'14': 90, '20': 20}, name='Mine')
        self.assertEqual({k: v for k, v in got.items() if k != 'maker'},
                         {'model': 11, 'dyes': [[5, 51], [6, 61]], 'perks': [436], 'character_perks': [104, 104], 'options': [[11, 255]] * 2, 'stats': {'14': 90}})
        self.assertEqual(got['maker']['name'], 'Mine')

    def test_colours_stay_when_only_the_look_was_not_changed(self):
        self.assertNotIn('dyes', made(base=1))
        self.assertEqual(made(base=1, colours=3)['dyes'], [[5, 52], [6, 62]])
        self.assertEqual(made(base=1, colours=3, swap=True)['dyes'], [[5, 62], [6, 52]])

    def test_a_shader_leaves_locked_colours_and_reaches_both_parts_of_a_gun(self):
        self.assertEqual(made(base=4, colours=7)['dyes'], [[0, 70], [1, 71]])
        self.assertEqual(made(base=1, colours=7)['dyes'], [[5, 70], [6, 71]])

    def test_a_sparrow_becomes_another_one(self):
        got = made(base=20, look=21, perks=['jump'])
        self.assertEqual({k: v for k, v in got.items() if k != 'maker'}, {'object': 207, 'dyes': [[14, 210]], 'character_perks': [104], 'options': [[11, 255]]})
        self.assertEqual(made(base=20, look=21, colours=20)['dyes'], [[14, 200]])
        self.assertEqual(made(base=20, colours=7)['dyes'], [[14, 70]])
        self.assertNotIn('object', made(base=20, colours=21))

    def test_a_shader_is_mixed_color_by_color(self):
        got = made(base=7, parts={'2': [8, 0], '0': [4, 1], '1': [7, 1]}, name='Mine')
        self.assertEqual(got, {'dyes': [[0, 2], [2, 80]], 'maker': {'base': 7, 'parts': {'2': [8, 0], '0': [4, 1], '1': [7, 1]}, 'name': 'Mine'}}, 'its own colour needs no entry')
        self.assertNotIn('dyes', made(base=7))
        text = json.dumps(making.share(GEAR, PERKS, got))
        self.assertEqual(making.compile_item(GEAR, PERKS, MOST, making.unshare(GEAR, text), HUNTER), got)

    def test_what_does_not_fit_is_refused(self):
        for pick, says in (({'base': 1, 'look': 3}, 'look'), ({'base': 4, 'look': 5}, 'look'), ({'base': 1, 'colours': 4}, 'colours'), ({'base': 7, 'look': 8}, 'shader'), ({'base': 20, 'look': 1}, 'look'),
                           ({'base': 20, 'look': 22}, 'look'), ({'base': 20, 'colours': 1}, 'colours'), ({'base': 20, 'colours': 4}, 'colours'),
                           ({'base': 1, 'colours': 20}, 'colours'), ({'base': 20, 'perks': ['wolf']}, 'sparrow'), ({'base': 20, 'stats': {'9': 160}}, 'stat'),
                           ({'base': 7, 'perks': ['jump']}, 'shader'), ({'base': 1, 'parts': {'0': [7, 0]}}, 'only a shader'),
                           ({'base': 7, 'parts': {'5': [8, 0]}}, 'color'), ({'base': 7, 'parts': {'0': [8, 5]}}, 'color'), ({'base': 7, 'parts': {'0': [1, 5]}}, 'color'),
                           ({'base': 99}, 'cannot'), ({'base': 4, 'perks': ['wolf']}, 'armour'), ({'base': 1, 'perks': ['none']}, 'not in your game'),
                           ({'base': 1, 'perks': ['big', 'big']}, 'too many'), ({'base': 1, 'stats': {'14': 91}}, '0 to 90'), ({'base': 1, 'stats': {'11': 5}}, 'stat'),
                           ({'base': 4, 'stats': {'14': 1}}, 'stat')):
            with self.subTest(pick), self.assertRaisesRegex(making.Wrong, says):
                made(**pick)
        self.assertEqual(made(base=4, look=6)['model'], 15)

    def test_the_file_keeps_the_other_items(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(making.load(tmp), {})
            making.put(tmp, '0x1', made(base=1, perks=['wolf']))
            making.put(tmp, '0x2', made(base=2))
            making.put(tmp, '0x1', None)
            self.assertEqual(list(making.load(tmp)), ['0x2'])
            self.assertIs(making.is_on(tmp), False, 'a new file is off')
            self.assertIs(json.loads(Path(tmp, making.FILE).read_text(encoding='utf-8'))['on'], False)
            making.switch(tmp, True)
            making.put(tmp, '0x4', made(base=1))
            self.assertEqual((making.is_on(tmp), list(making.load(tmp))), (True, ['0x2', '0x4']), 'items and switch keep each other')
            making.switch(tmp, False)
            self.assertEqual((making.is_on(tmp), list(making.load(tmp))), (False, ['0x2', '0x4']))
            self.assertEqual(os.listdir(tmp), [making.FILE])
            Path(tmp, making.FILE).write_text('{', encoding='utf-8')
            with self.assertRaises(making.Wrong):
                making.put(tmp, '0x3', made(base=1))
            self.assertEqual(Path(tmp, making.FILE).read_text(encoding='utf-8'), '{', 'a file that does not read is not written over')

    def test_a_shared_item_comes_back_the_same(self):
        item = made(base=1, look=2, colours=7, swap=True, perks=['wolf', 'wolf'], stats={'14': 3}, name='Mine')
        text = json.dumps(making.share(GEAR, PERKS, item))
        self.assertEqual(making.compile_item(GEAR, PERKS, MOST, making.unshare(GEAR, text), HUNTER), item)
        for bad in ('', '[]', '{}', '{"tiger-item": 1, "base": "0xffffffff"}', '{"tiger-item": 1, "base": "0x00000001", "stats": {"a": 1}}'):
            with self.subTest(bad), self.assertRaises(making.Wrong):
                making.unshare(GEAR, bad)


class Catalogue(unittest.TestCase):
    def test_the_projects_tables_give_guns_armour_and_shaders(self):
        im = types.SimpleNamespace(REPO=str(ROOT))
        folder = os.path.join(im.REPO, 'ps4', 'fixtures', '56578', 'items')
        names = {int(r[0]): {'hash': r[1], 'name': 'x', 'type': 't'} for r in catalogue.rows(folder, 'item-art-arrangement.tsv')}
        gear = catalogue.gear(im, names)
        guns = [g for g in gear.values() if g['slot'] in catalogue.WEAPON_SLOTS]
        self.assertGreater(len(guns), 500)
        self.assertTrue(all([ch for ch, _ in g['dyes']] == list(catalogue.SHADER_TO_GUN.values()) for g in guns), 'every gun has the two channels a shader goes to')
        self.assertTrue(any(g['slot'] == catalogue.SHADER_SLOT for g in gear.values()))
        sparrows = [g for g in gear.values() if g['slot'] == catalogue.SPARROW_SLOT]
        self.assertTrue(sparrows and all([ch for ch, _ in g['dyes']] == list(catalogue.SHADER_TO_SPARROW.values()) for g in sparrows))
        self.assertTrue(all(0 < g['object'] < catalogue.NO_OBJECT for g in sparrows), 'every sparrow has an object; 0 would be a Ghost')
        self.assertTrue(all(g['object'] == catalogue.NO_OBJECT for g in gear.values() if g['slot'] != catalogue.SPARROW_SLOT))
        most = catalogue.limits(gear.values())
        self.assertFalse(catalogue.LEVEL_STATS & set(most))
        self.assertTrue(all(0 < v <= 255 for v in most.values()), most)

    def test_a_node_says_its_perks_step_by_step_and_its_options(self):
        sys.path.insert(0, str(ROOT / 'tools' / 'item_manager'))
        import rebuild_perks as rp
        tg = rp.load_talent_grid()

        def listed(tag, count, body):
            return struct.pack('<QI4x', count, tag) + body
        steps = listed(rp.TAG_STEP_LIST, 2, b'') + listed(tg.PERK_LIST, 1, struct.pack('<HHI', 436, 0, 0)) + listed(tg.PERK_LIST, 2, struct.pack('<HHI', 7, 256, 0))
        ability = listed(tg.ABILITY_LIST, 1, struct.pack('<IIII', 0x1234, 0xFF, 0xFF000000, 9)) + bytes(16)
        d = bytes(16) + steps + ability
        random = {'index': 3, 'steps': 16, 'end': 16 + len(steps), 'roll': ('multi', 0, 2)}
        jump = {'index': 4, 'steps': 16 + len(steps), 'end': len(d), 'roll': None}
        self.assertEqual(catalogue.step_contents(rp, tg, catalogue.node_bytes(d, random), random['roll'], 0), ([436], []))
        self.assertEqual(catalogue.step_contents(rp, tg, catalogue.node_bytes(d, random), random['roll'], 1), ([7], []))
        self.assertEqual(catalogue.step_contents(rp, tg, catalogue.node_bytes(d, jump), jump['roll'], 0), ([], [(0x1234, 0xFF)]))

    def test_one_perk_on_many_items_is_listed_once(self):
        found = {}
        base = {'nodes': [{'nodeIndex': 0, 'steps': [{'icon': '/a/b.png'}]}, {'nodeIndex': 1, 'steps': [{}]}, {'nodeIndex': 2, 'steps': [{}]}]}
        texts = [{'steps': [{'nodeStepName': 'Wolfpack', 'nodeStepDescription': 'Splits.'}]}, {'steps': [{}]}, {'steps': [{'nodeStepName': 'Nothing in it'}]}]
        for name, rarity in (('Plain', 'Rare'), ('Rocket', 'Exotic')):
            catalogue.add_perks(found, [{'name': name, 'type': 'Launcher', 'cls': 'Any', 'rarity': rarity}], texts, base, lambda n, s: ([436], []) if n < 2 else ([], []), 'gun')
        self.assertEqual(len(found), 1)
        p = next(iter(found.values()))
        self.assertEqual((p['name'], p['icon'], p['perks'], p['items'], p['exotic']), ('Wolfpack', 'b.png', [436], ['Rocket', 'Plain'], True))


class OneClick(unittest.TestCase):
    """The item manager's "Item maker" button."""

    def test_it_is_started_once_and_not_on_our_servers(self):
        spec = importlib.util.spec_from_file_location('item_manager', ROOT / 'tools' / 'item_manager' / 'item_manager.py')
        im = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(im)
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            port = s.getsockname()[1]
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp, 'maker.py')  # stands in for item_maker.py: notes each start and takes the port
            script.write_text('import os, socket, sys, time\n'
                              "open(__file__ + '.starts', 'a').write(' '.join(sys.argv[1:]) + '\\n')\n"
                              "s = socket.create_server(('127.0.0.1', int(os.environ['D1_ITEM_MAKER_PORT'])))\n"
                              'time.sleep(60)\n', encoding='utf-8')
            with mock.patch.object(im, 'MAKER_SCRIPT', str(script)), mock.patch.dict(os.environ, {'D1_ITEM_MAKER_PORT': str(port)}), \
                    mock.patch.object(im, 'HOSTED', False):
                try:
                    for _ in range(2):
                        self.assertEqual(im.open_item_maker(), {'ok': True, 'url': f'http://127.0.0.1:{port}'})
                finally:
                    if im.MAKER['proc']:
                        im.MAKER['proc'].kill()
                        im.MAKER['proc'].wait()
            self.assertEqual(Path(str(script) + '.starts').read_text().splitlines(), [f'--no-browser --parent {os.getpid()}'])
        with mock.patch.object(im, 'HOSTED', True), self.assertRaises(im.Refused):
            im.open_item_maker()

    def test_it_ends_when_the_item_manager_does(self):
        waits = (f'import sys, threading; sys.path.insert(0, {str(ROOT / "lab" / "item-maker")!r}); import item_maker; '
                 'item_maker.end_with(int(sys.argv[1]), threading.Lock())')
        parent = ('import os, subprocess, sys, time; '
                  f'subprocess.Popen([sys.executable, "-c", {waits!r}, str(os.getpid())]); time.sleep(2)')
        # the waiting one holds the same output pipe, so this returns only once it has ended too
        subprocess.run([sys.executable, '-c', parent], stdout=subprocess.PIPE, timeout=30, check=True)


class Refused(Exception):
    pass


class Page(unittest.TestCase):
    """The page's server over a stand-in item manager with one Guardian."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.sent, self.held, self.running = [], [{'instance': '0x10', 'content': 1, 'equipped': True}], True
        im = types.SimpleNamespace(LOCK=threading.Lock(), Refused=Refused, DATA=self.tmp.name, ICONS=self.tmp.name, MAX_LIGHT_LEVEL=60)
        im._store_dir = lambda: self.tmp.name
        im._oracle_path = lambda: os.path.join(self.tmp.name, 'd1-oracle')
        im.responder_running = lambda: self.running
        im.read_store = dict
        im.current_profile = lambda rec: b''
        im.guardian_class = lambda obj: 'Hunter'
        im.guardian = lambda: {'editable': True, 'held': list(self.held)}
        im.lazy_icon = lambda name: False
        im.control = self.sent.append

        def give(content, quantity, level):
            if not self.running:
                raise Refused('the game is off')
            self.held.append({'instance': '0x11', 'content': content, 'equipped': False})
            return {'ok': True, 'delivered': True, 'message': 'given'}
        im.give = give
        self.maker = item_maker.Maker(im)
        self.maker.gear, self.maker.perks, self.maker.most, self.maker.ready = GEAR, PERKS, MOST, True
        self.server = ThreadingHTTPServer(('127.0.0.1', 0), item_maker.handler(self.maker))
        threading.Thread(target=self.server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def ask(self, path, body=None, **headers):
        port = self.server.server_address[1]
        c = http.client.HTTPConnection('127.0.0.1', port, timeout=10)
        head = {'Host': f'127.0.0.1:{port}', 'Content-Type': 'application/json', **headers}
        c.request('GET' if body is None else 'POST', path, None if body is None else json.dumps(body), head)
        r = c.getresponse()
        data = r.read()
        c.close()
        return r.status, json.loads(data) if 'json' in r.headers['Content-Type'] else data

    def test_the_switch_refits_every_item_both_ways(self):
        making.put(self.tmp.name, '0x10', made(base=1))
        making.put(self.tmp.name, '0x12', made(base=2))
        self.assertIs(self.ask('/api/state')[1]['on'], False)
        for on in (True, False):
            self.sent.clear()
            self.assertEqual(self.ask('/api/switch', {'on': on})[1]['on'], on)
            self.assertIs(self.ask('/api/state')[1]['on'], on)
            self.assertEqual('\n'.join(self.sent).split('\n'), ['refit 0x10', 'refit 0x12'])
        self.assertEqual(self.ask('/api/switch', {'on': 1})[0], 400)
        self.assertEqual(self.ask('/api/switch', {'on': True}, Origin='https://example.com')[0], 403)
        self.assertIs(making.is_on(self.tmp.name), False)
        self.running, self.sent[:] = False, []
        self.assertTrue(self.ask('/api/switch', {'on': True})[1]['ok'])
        self.assertEqual(self.sent, [], 'no game, nothing to tell')

    def test_save_make_share_and_back_to_the_original(self):
        making.switch(self.tmp.name, True)
        code, out = self.ask('/api/save', {'instance': '0x10', 'pick': {'base': 2, 'perks': ['wolf']}})
        self.assertTrue(code == 200 and out['ok'], out)
        self.assertEqual(making.load(self.tmp.name)['0x10']['maker']['base'], 1, 'what the item is comes from the Guardian, not the page')
        self.assertEqual(self.sent, ['refit 0x10'])
        code, out = self.ask('/api/make', {'pick': {'base': 2, 'perks': ['wolf']}})
        self.assertEqual((out['ok'], out['instance']), (True, '0x11'))
        self.assertEqual(making.load(self.tmp.name)['0x11']['perks'], [436])
        shared = self.ask('/api/share?instance=0x11')[1]
        self.assertEqual(self.ask('/api/unshare', {'text': json.dumps(shared)})[1]['pick']['base'], 2)
        self.ask('/api/reset', {'instance': '0x10'})
        self.assertEqual(list(making.load(self.tmp.name)), ['0x11'])

    def test_a_pick_that_can_not_be_gives_nothing(self):
        self.assertFalse(self.ask('/api/make', {'pick': {'base': 1, 'look': 3}})[1]['ok'])
        self.assertEqual(len(self.held), 1, 'checked before the item is given')
        self.running = False
        self.assertEqual(self.ask('/api/make', {'pick': {'base': 1}})[1]['error'], 'the game is off')
        self.assertFalse(self.ask('/api/save', {'instance': '0x99', 'pick': {}})[1]['ok'])
        self.assertEqual(self.ask('/api/save', {})[0], 400)
        self.assertEqual(making.load(self.tmp.name), {})

    def test_only_this_pcs_own_page_gets_in(self):
        for headers in ({'Host': 'example.com'}, {'Origin': 'https://example.com'}):
            self.assertEqual(self.ask('/api/state', **headers)[0], 403)
            self.assertEqual(self.ask('/api/reset', {'instance': '0x10'}, **headers)[0], 403)
        self.assertEqual(self.ask('/api/reset', {'instance': '0x10'}, **{'Content-Type': 'text/plain'})[0], 403)
        for path in item_maker.PAGE:
            self.assertEqual(self.ask(path)[0], 200)
        self.assertEqual(self.ask('/../catalogue.py')[0], 404)

    def test_an_old_server_is_noticed(self):
        self.assertIsNone(self.maker.server_knows())
        exe = Path(self.tmp.name, 'd1-responder' + ('.exe' if os.name == 'nt' else ''))
        for held, knows in ((b'D1_ORNAMENTS', False), (b'..D1_CUSTOM_ITEMS..', True)):
            exe.write_bytes(held)
            self.assertEqual(self.maker.server_knows(), knows)

    def test_the_pages_script_reads(self):
        node = shutil.which('node')
        if not node:
            self.skipTest('no Node.js here')
        subprocess.run([node, '--check', str(ROOT / 'lab' / 'item-maker' / 'web' / 'maker.js')], check=True)


if __name__ == '__main__':
    unittest.main()
