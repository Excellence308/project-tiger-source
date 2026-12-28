# SPDX-License-Identifier: GPL-2.0-or-later
"""The raids' script blocks and phase-opened encounters (raids.json), against the raid scripts.

- Each raid with an authored script (ps4/scripts/56578) carries its `@phase` rows, in order.
- Every encounter the generator pairs with a phase opens on that phase, and the phase exists.
- An encounter that ends before the next one opens (ends_on) does so on a phase between the two, as the generator says.
- The pairing is a LAB stand-in (ours); a phase-count mismatch is recorded in needs_evidence.
- Regenerating from the committed file changes nothing in begins_on/ends_on/script (the generator carries
  the curated capture data forward).
"""
import copy
import importlib.util
import json
from pathlib import Path
import unittest

REPO = Path(__file__).resolve().parents[1]
ACTIVITIES = REPO / 'ps4' / 'fixtures' / '56578' / 'activities'


def load_generator():
    spec = importlib.util.spec_from_file_location('activities_defs', REPO / 'tools' / 'ps4_setup' / 'd1-activities-defs.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def openers(encounter):
    b = encounter['begins_on']
    return b if isinstance(b, list) else [b]


class RaidScriptPhases(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = load_generator()
        cls.raids = {r['name']: r for r in json.loads(
            (ACTIVITIES / 'definitions' / 'raids.json').read_text(encoding='utf-8'))['activities']}

    def test_phases_come_from_the_script_roots_in_order(self):
        for name, (folder, pairs) in self.gen.RAID_PHASE_FOR.items():
            script = self.raids[name]['script']
            self.assertEqual(script, self.gen.read_raid_script(folder), name)
            self.assertTrue(script['phases'], name)
            self.assertTrue(set(pairs.values()) <= set(script['phases']), name)

    def test_paired_encounters_open_on_their_phase(self):
        for name, (folder, pairs) in self.gen.RAID_PHASE_FOR.items():
            by_id = {e['id']: e for e in self.raids[name]['encounters']}
            for eid, phase in pairs.items():
                self.assertIn({'script_phase': phase}, openers(by_id[eid]), f'{name}/{eid}')
            order = [self.raids[name]['script']['phases'].index(p) for p in pairs.values()]
            self.assertEqual(order, sorted(order), f'{name}: phases in play order')

    def test_an_early_end_is_the_generators_and_lies_before_the_next_opening(self):
        ends = {name: {e['id']: e['ends_on'] for e in r['encounters'] if 'ends_on' in e} for name, r in self.raids.items()}
        self.assertEqual({name: e for name, e in ends.items() if e},
                         {name: {eid: {'script_phase': p} for eid, p in e.items()} for name, e in self.gen.RAID_ENDS_FOR.items()})
        for name, of in self.gen.RAID_ENDS_FOR.items():
            pairs, phases = self.gen.RAID_PHASE_FOR[name][1], self.raids[name]['script']['phases']
            order = [e['id'] for e in self.raids[name]['encounters']]
            for eid, phase in of.items():
                following = order[order.index(eid) + 1]
                self.assertNotIn(phase, pairs.values(), f'{name}/{eid}: a phase that opens no encounter')
                self.assertLess(phases.index(pairs[eid]), phases.index(phase), f'{name}/{eid}')
                self.assertLess(phases.index(phase), phases.index(pairs[following]), f'{name}/{eid}')

    def test_capture_openers_are_kept_beside_the_phase(self):
        for e in self.raids["Crota's End"]['encounters']:
            kinds = {next(iter(o)) if isinstance(o, dict) else o for o in openers(e)}
            self.assertIn('script_phase', kinds, e['id'])
            self.assertTrue(kinds & {'slice_entered', 'trigger'}, f"{e['id']} keeps the capture's opener")

    def test_a_count_mismatch_is_recorded(self):
        for name, r in self.raids.items():
            n_ph, n_enc = len(r['script']['phases']), len(r['encounters'])
            notes = ' '.join(r['needs_evidence'])
            self.assertIn('LAB stand-in', notes, name)
            if n_ph != n_enc:
                self.assertIn(f'{n_ph} script phases but {n_enc} encounters', notes, name)

    def test_regenerating_keeps_the_committed_openings(self):
        catalog = json.loads((ACTIVITIES / 'catalog.json').read_text(encoding='utf-8'))
        sequences = {p.stem: json.loads(p.read_text(encoding='utf-8')) for p in sorted((ACTIVITIES / 'sequences').glob('*.json'))}
        again = {r['name']: r for r in self.gen.raid_defs(catalog, sequences, {}, {r['id']: r for r in self.raids.values()})}
        for name, r in self.raids.items():
            self.assertEqual(again[name]['script'], r['script'], name)
            self.assertEqual([e['begins_on'] for e in again[name]['encounters']],
                             [e['begins_on'] for e in r['encounters']], name)
            self.assertEqual([e.get('ends_on') for e in again[name]['encounters']],
                             [e.get('ends_on') for e in r['encounters']], name)
            self.assertEqual([e['evidence'] for e in again[name]['encounters']],
                             [e['evidence'] for e in r['encounters']], name)

    def test_a_raids_chests_are_the_generators(self):
        for name, r in self.raids.items():
            d = copy.deepcopy(r)
            for e in d['encounters']:  # the lists as the community tables give them; the Vault's by level come after the chests
                e['rewards'] = [{k: v for k, v in w.items() if k != 'activity_hashes'} for w in e.get('rewards', []) if not w['label'].startswith('year 1')]
            d['chests'] = self.gen.raid_chests(name, d['encounters'])
            if name == 'Vault of Glass':
                levels = {h: n for n, h in ((26, 2659248071), (30, 2659248068), (31, 2659248069), (42, 856898338), (42, 4038697181))}
                self.gen.vault_loot_by_level(d, levels)
                self.assertEqual([e.get('rewards', []) for e in d['encounters']], [e.get('rewards', []) for e in r['encounters']])
            self.assertEqual(d['chests'], r.get('chests', []), name)
        chests = self.raids['Vault of Glass']['chests']
        self.assertEqual(len({c['incident'] for c in chests}), len(chests), 'each has an incident of its own')
        seen = {c['incident'] for c in chests if 'NOT seen' not in c['evidence']['source']}
        self.assertEqual(seen, {2731, 2402}, 'an incident the client was not seen to send says so')
        self.assertFalse({c['id'] for c in chests} & {e['id'] for r in self.raids.values() for e in r['encounters']}, 'and a lockout of its own')


if __name__ == '__main__':
    unittest.main()
