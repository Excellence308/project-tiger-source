# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/ps4_setup/d1-postgame-watch.py offline: a fake run folder, a hand-written activity-host.log, no game,
no relay, no private inputs. The watcher's sleeps are injected, and the fake sleep plays the other side (the
store taking its control file, the responder taking a profile push), so the tests run in well under a second.
"""
import importlib.util
from pathlib import Path
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / 'tools' / 'ps4_setup' / 'd1-postgame-watch.py'

spec = importlib.util.spec_from_file_location('d1_postgame_watch', SCRIPT)
watch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(watch)

CUES = [
    'client is now in slice set 96 (the Divide)',
    'client is now in slice set 104 (Dock 13)',
    'the cohort is exactly zero',
    'mission step 1 at 10', 'mission step 2 at 11', 'mission step 3 at 12', 'mission step 4 at 13',
]


class Watch(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        t = Path(self._tmp.name)
        self.run_dir, self.logs, self.fx = t / 'run', t / 'logs', t / 'fx'
        for d in (self.run_dir, self.logs, self.fx / 'postgame', self.fx / 'characters' / 'grants', self.fx / 'mission'):
            d.mkdir(parents=True)
        for rel in ('postgame/profile-active164-xp0.draft.bin', 'postgame/profile-active164-xp900.draft.bin',
                    'postgame/arcadia-profile-xp900-owned.draft.bin', 'postgame/arcadia-3517-inventory.draft.bin',
                    'postgame/agr-postgame-scoreboard-arcadia-ratio30.draft.txt', 'mission/agr-postgame-phase7.draft.txt',
                    'characters/grants/khvostov-3598.bin', 'characters/grants/profile-tutorial-th.bin'):
            (self.fx / rel).write_bytes(rel.encode())
        (self.logs / 'activity-host.log').write_text('\n'.join(CUES) + '\n')
        self.control = t / 'store-control.txt'
        self.taken = []   # what the store would have read, batch by batch
        self.pushed = []  # the content of each profile-push.bin the responder would have taken
        self.extras = []  # the .item and .soid beside each (None when absent)
        self.published = []

    def sleep(self, _seconds, take_store=True):
        if take_store and self.control.exists():
            self.taken.append(self.control.read_text().splitlines())
            self.control.unlink()
        push = self.run_dir / 'profile-push.bin'
        if push.exists():
            self.pushed.append(push.read_bytes()); push.unlink()
            item, soid = push.with_suffix('.item'), push.with_suffix('.soid')
            self.extras.append((item.read_bytes().decode() if item.exists() else None,
                                soid.read_text().strip() if soid.exists() else None))
        ah = self.run_dir / 'ah-control.txt'
        if ah.exists():
            self.published.append(ah.read_text().strip()); ah.unlink()

    def watcher(self, store, control=None):
        """store True/False pins the mode; None reads it from the set's files as the hosted run does."""
        calls = iter([True] * 8 + [False])  # allow a poll for each targeted batch
        return watch.Watcher(str(self.run_dir), str(self.logs), str(self.fx), 1, store=store,
                             control=str(self.control) if control else '', sleep=self.sleep,
                             alive=lambda: next(calls, False), taken_wait=3, poll=0, settle=0)

    def settings(self, env=None):
        return watch.store_settings(str(self.run_dir), str(self.logs), env or {})

    def quick_cue(self):
        (self.logs / 'activity-host.log').write_text('activity 0x6e0dae89 complete\n')

    def log(self):
        return (self.logs / 'postgame-watch.log').read_text()

    def test_store_on_sends_the_states_through_the_control_file_and_never_pushes_a_profile(self):
        self.assertEqual(self.watcher(True, control=True).run_loop(), 0)
        self.assertEqual(self.taken, [['activity 164', 'xp 0'], ['xp 900'], ['complete 164', 'give 2390487995']])
        self.assertEqual(self.pushed, [])
        self.assertFalse((self.run_dir / 'profile-push.bin').exists())
        self.assertFalse((self.run_dir / 'profile-push.item').exists())
        self.assertEqual(len(self.published), 1)  # one ordered pair
        self.assertIn('STORE MODE', self.log())
        self.assertIn('store control (activity 164, XP 0): activity 164; xp 0', self.log())

    def test_board_and_phase_share_a_command_without_fixed_screen_delays(self):
        self.fx = self.fx.rename(self.fx.with_name('my fixtures'))
        w = self.watcher(True, control=True)
        calls = []
        w.sleep = lambda seconds: (calls.append(seconds), self.sleep(seconds))
        self.assertEqual(w.run_loop(), 0)
        self.assertLessEqual(max(calls), 1)
        self.assertEqual(self.published, [f"postgame 0x4786c0e0 {w.need['scoreboard']}\t{w.need['phase7']}"])

    def test_busy_control_files_keep_the_other_players_commands(self):
        w = self.watcher(True, control=True)
        w.check_files()
        w.sleep = lambda _: None
        ah = self.run_dir / 'ah-control.txt'
        ah.write_text('clients@7 0x1 another list\n')
        self.control.write_text('kill 0x7\n')
        self.assertFalse(w.publish_results(5))
        w.store_state(['xp 900'], 'test', self.control)
        w.flush_store()
        self.assertEqual(ah.read_text(), 'clients@7 0x1 another list\n')
        self.assertEqual(self.control.read_text(), 'kill 0x7\n')

    def test_busy_store_retries_targeted_batches_in_order_without_repeating_results(self):
        self.mp_logs([5, 7])
        self.control.write_text('kill 0x7\n')
        w = self.watcher(True, control=True)
        w.mp_fixed = True
        w.poll = 60
        w.taken_wait = 120
        w.alive = iter([True] * 10 + [False]).__next__
        elapsed = 0

        def sleep(seconds):
            nonlocal elapsed
            elapsed += seconds
            self.sleep(seconds, take_store=elapsed > w.taken_wait)

        w.sleep = sleep
        self.assertEqual(w.run_loop(), 0)
        self.assertEqual(self.taken.pop(0), ['kill 0x7'])
        a, b = '0xd10100000aaaa101', '0xd10100000bbbb101'
        self.assertEqual(self.taken, [[f'as {c} {line}' for line in batch]
                                     for batch in (['activity 164', 'xp 0'], ['xp 900'], ['complete 164', 'give 2390487995'])
                                     for c in (a, b)])
        self.assertEqual([p.split()[0] for p in self.published], ['postgame@5', 'postgame@7'])

    def test_slow_store_take_does_not_repeat_a_published_grant(self):
        w = self.watcher(True, control=True)
        now = 0
        w.clock = lambda: now
        w.sleep = lambda _: self.fail('the host must remain responsive')
        w.store_state(['give 2390487995'], 'reward', self.control)
        w.flush_store()
        now += w.taken_wait
        w.flush_store()
        w.flush_store()
        self.assertEqual(self.log().count('NOT taken'), 1)
        self.sleep(0)
        w.flush_store()
        self.sleep(0)
        self.assertEqual(self.taken, [['give 2390487995']])

    def test_store_and_host_progress_independently_during_completion(self):
        self.quick_cue()
        w = self.watcher(True, control=True)
        w.poll, w.settle = 2, 3
        elapsed = 0
        w.clock = lambda: elapsed

        def advance(seconds):
            nonlocal elapsed
            self.assertEqual(seconds, w.poll)
            if not elapsed:
                self.assertTrue(self.control.exists())
                self.assertTrue((self.run_dir / 'ah-control.txt').exists())
            elapsed += seconds
            self.sleep(seconds, take_store=elapsed >= 6)

        w.sleep = advance
        self.assertEqual(w.run_loop(), 0)
        self.assertEqual(len(self.published), 1)
        self.assertEqual(self.taken, [['complete 164', 'give 2390487995']])

    def test_pending_host_does_not_block_ordered_store_updates_or_settling(self):
        w = self.watcher(True, control=True)
        w.check_files()
        w.settle = 3
        now = 0
        w.clock = lambda: now
        w.sleep = lambda _: self.fail('mailbox handling must not sleep')
        self.assertTrue(w.publish_results(5))
        w.store_state(['xp 0'], 'first', self.control)
        w.store_state(['xp 900'], 'second', self.control)
        w.flush_store()
        self.assertEqual(self.control.read_text(), 'xp 0\n')
        self.control.unlink()
        w.flush_store()
        self.assertFalse(self.control.exists())
        now += w.settle
        w.flush_store()
        self.assertEqual(self.control.read_text(), 'xp 900\n')
        self.assertFalse(w.mailbox_ready('host'))

    def test_busy_mailbox_retries_without_another_cue_or_duplicate_rewards(self):
        self.quick_cue()
        w = self.watcher(True, control=True)
        original = w.publish_results
        attempts = []

        def publish(conn):
            attempts.append(conn)
            return len(attempts) > 1 and original(conn)

        w.publish_results = publish
        w.alive = iter([True, True, False]).__next__
        self.assertEqual(w.run_loop(), 0)
        self.assertEqual(attempts, [None, None])
        self.assertEqual(len(self.published), 1)
        self.assertEqual(self.taken, [['complete 164', 'give 2390487995']])

    def test_a_missing_board_still_requests_continue_and_a_slow_take_is_not_replayed(self):
        (self.fx / 'postgame/agr-postgame-scoreboard-arcadia-ratio30.draft.txt').unlink()
        w = self.watcher(True, control=True)
        w.check_files()
        w.sleep = lambda _: None
        self.assertTrue(w.publish_results(5))
        self.assertIn('phase7', (self.run_dir / 'ah-control.txt').read_text())

    def test_it_waits_for_the_host_log_before_it_reads_anything(self):
        # This PC on Windows: the watcher starts before the boot has made the log folder
        w = self.watcher(None)
        w.logs, w.host_log, w.out = (str(self.logs / 'boot' / n) for n in ('', 'activity-host.log', 'postgame-watch.log'))
        w.start_timeout = 0
        self.assertEqual(w.run_loop(), 2)
        self.assertFalse((self.logs / 'boot').exists())

    def test_another_missions_slice_sets_are_not_its_cues(self):
        follow = 'activity follow: the client launched activity hash 0x{:08x} = index {}; publishing it instead of 416'
        log = self.logs / 'activity-host.log'
        log.write_text('\n'.join([follow.format(0xdd37b123, 182)] + CUES) + '\n')
        self.assertEqual(self.watcher(True, control=True).run_loop(), 0)
        self.assertEqual((self.taken, self.published), ([], []))
        log.write_text('\n'.join([follow.format(0xdd37b123, 182)] + CUES + [follow.format(0x6e0dae89, 164)] + CUES) + '\n')
        self.assertEqual(self.watcher(True, control=True).run_loop(), 0)
        self.assertEqual(self.taken[0], ['activity 164', 'xp 0'])
        self.assertEqual(len(self.published), 1)

    def test_store_off_copies_the_fixture_profiles_as_before(self):
        self.assertEqual(self.watcher(False).run_loop(), 0)
        names = [b.decode() for b in self.pushed]
        self.assertEqual(names, ['postgame/profile-active164-xp0.draft.bin', 'postgame/profile-active164-xp900.draft.bin',
                                 'postgame/arcadia-profile-xp900-owned.draft.bin'])
        self.assertEqual(self.taken, [])
        self.assertEqual((self.run_dir / 'profile-push.soid').read_text(), 'd1000000000003f1\n')
        self.assertEqual(len(self.published), 1)
        self.assertIn('PUSH MODE', self.log())

    def test_store_on_without_a_control_file_touches_no_profile(self):
        self.assertEqual(self.watcher(True).run_loop(), 0)
        self.assertEqual((self.taken, self.pushed), ([], []))
        self.assertIn('no D1_STORE_CONTROL', self.log())
        self.assertEqual(len(self.published), 1)

    def test_decoy_store_knobs_do_not_turn_the_store_on_but_d1_store_does(self):
        env = self.logs / 'server-environment.txt'
        decoys = 'D1_STORE_DIR=/srv/store\nD1_STORE_PLAYER=local\nD1_STORE_SEED_COMPLETED=164\nD1_STORE_SAVE_SECS=300\n'
        env.write_text(decoys)
        self.assertEqual(self.settings(), (True, False, ''))
        env.write_text(decoys + 'D1_STORE=1\nD1_STORE_CONTROL=/x/control.txt\n')
        self.assertEqual(self.settings(), (True, True, '/x/control.txt'))
        self.assertEqual(self.settings({'D1_STORE': '0'}), (True, True, '/x/control.txt'))  # any source on wins
        env.write_text('D1_STORE=0\n')
        self.assertEqual(self.settings({'D1_STORE': '0'}), (True, False, ''))

    def test_store_env_in_the_run_folder_alone_turns_the_store_on(self):
        (self.run_dir / 'store.env').write_text(f'D1_STORE=1\nD1_STORE_CONTROL={self.control}\n')
        self.assertEqual(self.settings(), (True, True, str(self.control)))
        (self.run_dir / 'store.env').unlink()
        (self.run_dir / 'server-environment.txt').write_text('D1_STORE=1\n')
        self.assertEqual(self.settings(), (True, True, ''))
        (self.run_dir / 'store.env').write_text(f'D1_STORE=1\nD1_STORE_CONTROL={self.control}\n')
        self.assertEqual(self.watcher(None).run_loop(), 0)
        self.assertEqual(self.taken, [['activity 164', 'xp 0'], ['xp 900'], ['complete 164', 'give 2390487995']])
        self.assertEqual(self.pushed, [])

    def test_no_readable_settings_pushes_no_profile_and_still_publishes(self):
        self.assertEqual(self.settings(), (False, False, ''))
        self.assertEqual(self.watcher(None).run_loop(), 0)
        self.assertEqual((self.taken, self.pushed), ([], []))
        self.assertFalse((self.run_dir / 'profile-push.bin').exists())
        self.assertIn('cannot tell whether the store is on; no profile pushed', self.log())
        self.assertEqual(len(self.published), 1)

    def test_a_readable_file_saying_the_store_is_off_pushes_the_fixtures(self):
        (self.logs / 'server-environment.txt').write_text('D1_STORE_DIR=/srv/store\n')
        self.assertEqual(self.watcher(None).run_loop(), 0)
        self.assertEqual(len(self.pushed), 3)

    def test_the_quick_cue_store_off_pushes_the_rifle_then_the_owned_profile_then_the_lists(self):
        self.quick_cue()
        self.assertEqual(self.watcher(False).run_loop(), 0)
        self.assertEqual([b.decode() for b in self.pushed], ['characters/grants/profile-tutorial-th.bin',
                                                             'postgame/arcadia-profile-xp900-owned.draft.bin'])
        self.assertEqual(self.extras, [('characters/grants/khvostov-3598.bin', 'd100000000000401'),
                                       ('postgame/arcadia-3517-inventory.draft.bin', 'd1000000000003f1')])
        self.assertEqual(len(self.published), 1)
        for pair in self.published:
            board, phase = pair.split('\t')
            self.assertTrue(board.endswith('scoreboard-arcadia-ratio30.draft.txt'))
            self.assertTrue(phase.endswith('agr-postgame-phase7.draft.txt'))

    def test_the_quick_cue_store_on_writes_no_profile_file(self):
        self.quick_cue()
        self.assertEqual(self.watcher(True, control=True).run_loop(), 0)
        self.assertEqual(self.taken, [['complete 164', 'give 2390487995']])
        self.assertEqual((self.pushed, self.extras), ([], []))
        self.assertIn('Breach rifle grant is skipped', self.log())
        self.assertEqual(len(self.published), 1)

    def test_a_missing_fixture_stops_the_store_off_watcher(self):
        (self.fx / 'postgame' / 'profile-active164-xp0.draft.bin').unlink()
        self.assertEqual(self.watcher(False).run_loop(), 3)
        self.assertIn('MISSING xp0', self.log())


    # ---- D1_MP: several players in one set, each connection its own instance ----

    def mp_logs(self, order):
        """An activity-host.log of connections 5 and 7 interleaved (`order` lists the connection per cue, cue by
        cue), their accounts, and the responder's own lines filing each account's character."""
        # The servers' own format: colour codes inside the span too, as the live logs have them.
        span = lambda n, who='': (f'\x1b[2m2026-01-01T00:00:00Z\x1b[0m \x1b[32m INFO\x1b[0m \x1b[1mconn\x1b[0m\x1b[1m{{\x1b[0m'
                                  f'\x1b[3ms\x1b[0m\x1b[2m=\x1b[0m{n} \x1b[3mp\x1b[0m\x1b[2m=\x1b[0m?{who}\x1b[1m}}\x1b[0m\x1b[2m:\x1b[0m')
        host = ['the host starts']
        for conn, acct in ((5, 0xd10100000aaaa001), (7, 0xd10100000bbbb001)):
            host.append(f'{span(conn)} state: connection {conn} is account {acct:#018x}')
        for cue in CUES:
            for conn in order:
                host.append(f'{span(conn)} state: {cue}')
        (self.logs / 'activity-host.log').write_text('\n'.join(host) + '\n')
        (self.logs / 'responder.log').write_text(
            span(0, " p=A") + " MP: connection #0 is 'A', account 0xd10100000aaaa001, in fireteam 0xf17e000000000002: character 0xd10100000aaaa101, profile 0xd10100000aaaa201\n"
            + span(1, " p=B") + " MP: connection #1 is 'B', account 0xd10100000bbbb001, in fireteam 0xf17e000000000003: character 0xd10100000bbbb101, profile 0xd10100000bbbb201\n")

    def test_mp_each_connection_gets_its_own_targeted_batches_and_its_own_lists(self):
        self.mp_logs([5, 7])
        w = self.watcher(True, control=True); w.mp_fixed = True
        self.assertEqual(w.run_loop(), 0)
        a, b = '0xd10100000aaaa101', '0xd10100000bbbb101'
        # Each player's stages run once, on their own character; none is untargeted.
        self.assertEqual(self.taken, [[f'as {a} activity 164', f'as {a} xp 0'], [f'as {b} activity 164', f'as {b} xp 0'],
                                      [f'as {a} xp 900'], [f'as {b} xp 900'],
                                      [f'as {a} complete 164', f'as {a} give 2390487995'],
                                      [f'as {b} complete 164', f'as {b} give 2390487995']])
        # ...and the lists go to the connection that finished, scoreboard then phase 7, each time.
        self.assertEqual([p.split()[0] for p in self.published], ['postgame@5', 'postgame@7'])
        for pair in self.published:
            board, phase = pair.split('\t')
            self.assertTrue(board.endswith('scoreboard-arcadia-ratio30.draft.txt'))
            self.assertTrue(phase.endswith('agr-postgame-phase7.draft.txt'))
        self.assertTrue(all(not t.startswith(('activity', 'xp', 'complete', 'give')) for batch in self.taken for t in batch))

    def test_mp_one_finishing_instance_runs_its_stages_once_for_its_own_connection(self):
        self.mp_logs([5])
        w = self.watcher(True, control=True); w.mp_fixed = True
        self.assertEqual(w.run_loop(), 0)
        self.assertEqual(len(self.published), 1)
        self.assertEqual({p.split()[0] for p in self.published}, {'postgame@5'})
        self.assertEqual(self.taken[-1], ['as 0xd10100000aaaa101 complete 164', 'as 0xd10100000aaaa101 give 2390487995'])

    def test_mp_a_character_the_logs_do_not_name_gets_no_store_line_and_never_the_hosts(self):
        self.mp_logs([5])
        (self.logs / 'responder.log').write_text('nothing here\n')
        w = self.watcher(True, control=True); w.mp_fixed = True
        self.assertEqual(w.run_loop(), 0)
        self.assertEqual(self.taken, [])
        self.assertIn('no character known for this connection', self.log())
        self.assertEqual(len(self.published), 1)  # the lists still reach the connection

    def test_mp_off_ignores_the_connection_numbers_as_before(self):
        self.mp_logs([5, 7])
        w = self.watcher(True, control=True)
        self.assertEqual(w.run_loop(), 0)
        self.assertEqual(self.taken[0], ['activity 164', 'xp 0'])
        self.assertTrue(all(p.startswith('postgame 0x4786c0e0') for p in self.published))

    def test_d1_mp_is_read_from_the_same_sources_as_the_store(self):
        self.assertFalse(watch.mp_setting(str(self.run_dir), str(self.logs), {}))
        self.assertTrue(watch.mp_setting(str(self.run_dir), str(self.logs), {'D1_MP': '1'}))
        (self.logs / 'server-environment.txt').write_text('D1_MP=1\n')
        self.assertTrue(watch.mp_setting(str(self.run_dir), str(self.logs), {}))


if __name__ == '__main__':
    unittest.main()
