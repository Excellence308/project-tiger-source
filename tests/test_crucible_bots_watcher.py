# SPDX-License-Identifier: GPL-2.0-or-later
"""The bots' watcher (lab/crucible-bots/bodylab/matchbots.py) stays, says why something ended, and opens no windows. Offline: no game, no
emulator, and only processes of its own are started and ended."""
import ast
import contextlib
import io
import os
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

LAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
sys.path.insert(0, str(LAB))
import matchbots  # noqa: E402


class Watcher(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.log = Path(folder.name) / 'matchbots.txt'
        for name, value in (('OUT', str(self.log)), ('HERE', folder.name), ('WATCHER_FILE', str(Path(folder.name) / 'matchbots.pid'))):
            p = mock.patch.object(matchbots, name, value)
            p.start()
            self.addCleanup(p.stop)
        self.folder = Path(folder.name)

    def test_no_helper_opens_a_window(self):
        calls = [n for n in (q for f in ('matchbots.py', 'guest.py') for q in ast.walk(ast.parse((LAB / f).read_text(encoding='utf-8'))))
                 if isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute) and getattr(n.func.value, 'id', '') == 'subprocess' and n.func.attr in ('run', 'Popen')]
        self.assertGreater(len(calls), 3)
        for c in calls:
            with self.subTest(line=c.lineno):
                self.assertIn('NO_WINDOW', [getattr(k.value, 'id', '') for k in c.keywords if k.arg is None])

    def test_it_goes_on_without_a_console(self):
        gone = types.SimpleNamespace(write=mock.Mock(side_effect=OSError('no console')), flush=lambda: None)
        with contextlib.redirect_stdout(gone):
            matchbots.say('still here')
        self.assertIn('still here', self.log.read_text(encoding='utf-8'))

    def test_what_goes_wrong_is_written_down_and_it_starts_over(self):
        for wrong in (RuntimeError('a bad round'), SystemExit('no files')):
            with self.subTest(wrong=wrong), contextlib.redirect_stdout(io.StringIO()), mock.patch.object(matchbots.time, 'sleep') as sleep, \
                    mock.patch.object(matchbots, 'main', side_effect=[wrong, 'done']) as main:
                self.assertEqual(matchbots.keep_going(), 'done')
                self.assertEqual(main.call_count, 2)
                sleep.assert_called_once_with(5.0)
                self.assertIn(str(wrong), self.log.read_text(encoding='utf-8'))

    def test_it_does_not_start_over_against_a_newer_watcher(self):
        def goes_wrong():
            Path(matchbots.WATCHER_FILE).write_text('1', encoding='utf-8')
            raise RuntimeError('a bad round')
        with contextlib.redirect_stdout(io.StringIO()), mock.patch.object(matchbots.time, 'sleep'), \
                mock.patch.object(matchbots, 'main', side_effect=goes_wrong) as main:
            self.assertIsNone(matchbots.keep_going())
            self.assertEqual(main.call_count, 1)

    def test_only_this_folders_own_brain_runs_count_as_leftovers(self):
        other = Path(tempfile.mkdtemp(dir=self.folder))
        runs = []
        for folder in (self.folder, other):
            (folder / 'brainsrun.py').write_text('import time; time.sleep(60)', encoding='utf-8')
            runs.append(subprocess.Popen([sys.executable, str(folder / 'brainsrun.py')], **matchbots.NO_WINDOW))
            self.addCleanup(runs[-1].wait)
            self.addCleanup(runs[-1].kill)
        with mock.patch.object(matchbots.guest, 'find', return_value=None):       # (a game that runs while you test is older than these)
            got = matchbots.older_runs()
        self.assertIn(runs[0].pid, got)
        self.assertNotIn(runs[1].pid, got)

    def test_ctrl_c_ends_it(self):
        with contextlib.redirect_stdout(io.StringIO()), mock.patch.object(matchbots, 'main', side_effect=KeyboardInterrupt), self.assertRaises(KeyboardInterrupt):
            matchbots.keep_going()

    def test_a_run_that_ended_with_an_error_says_why(self):
        self.assertEqual(matchbots.ended(0, 'all sorts of things'), 'brains ended (0)')
        got = matchbots.ended(1, 'an early line\n\ntwo\nOSError: the game is gone\n', lines=2)
        self.assertIn('(1)', got)
        self.assertIn('OSError: the game is gone', got)
        self.assertNotIn('early', got)

    def leftovers(self, *found):
        """end_leftovers() with what the process list says each time it is asked -> the programs that were ended by force."""
        ended = []
        with contextlib.redirect_stdout(io.StringIO()), mock.patch.object(matchbots, 'older_runs', side_effect=list(found)), \
                mock.patch.object(matchbots.time, 'sleep'), mock.patch.object(matchbots.guest, 'end', side_effect=ended.append):
            matchbots.end_leftovers(wait_s=0.0)
        return ended

    def test_a_brain_run_of_an_earlier_game_is_told_to_end_first(self):
        self.assertEqual(self.leftovers([]), [])
        self.assertFalse((self.folder / 'brain-control.txt').exists(), 'nothing is left: nobody is told anything')
        self.assertEqual(self.leftovers([42], []), [], 'it ended by itself')
        self.assertEqual((self.folder / 'brain-control.txt').read_text(encoding='utf-8'), 'stop')
        self.assertEqual(self.leftovers([42], [42]), [42], 'it did not')


if __name__ == '__main__':
    unittest.main()
