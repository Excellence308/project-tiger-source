# SPDX-License-Identifier: GPL-2.0-or-later
"""What the game's log says of where you are (lab/crucible-bots/bodylab/gamelog.py). Offline."""
import os
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

BODYLAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
sys.path.insert(0, str(BODYLAB))
try:
    import brain
    import gamelog
finally:
    sys.path.remove(str(BODYLAB))


class WhoseLog(unittest.TestCase):
    def test_the_running_clients_own_without_being_told(self):
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp, 'user', 'log', 'shad_log.txt')
            log.parent.mkdir(parents=True)
            log.write_text("world_controller: successfully changed world to: city\nx: Entering state 'activity:in_world' for reason\n", encoding='utf-8')
            client = types.SimpleNamespace(exe=str(Path(tmp, 'd1native.exe')), pid=os.getpid())
            env = {k: v for k, v in os.environ.items() if k != 'D1_SHAD_LOG'}
            with mock.patch.dict(os.environ, env, clear=True), mock.patch.object(brain, '_SHAD_LOG', None), mock.patch.object(brain, 'GAMELOG', [None]), \
                    mock.patch.object(brain.guest, 'find', return_value=client), mock.patch.object(brain, '_USUAL_LOG', str(Path(tmp, 'none.txt'))), \
                    mock.patch.object(brain.guest, 'WINDOWS', True):
                self.assertEqual(brain._game_log(), ('activity:in_world', 'city', 1))


class TheLog(unittest.TestCase):
    def test_where_you_are_whatever_else_is_written(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, 'log.txt')
            log = gamelog.GameLog(str(path))
            self.assertEqual(log.read(), (None, None, 0))
            line = "world_controller: successfully changed world to: city\nx: Entering state 'activity:in_world' for reason\n"
            path.write_text(line, encoding='utf-8', newline='\n')
            self.assertEqual(log.read(), ('activity:in_world', 'city', 1))
            with open(path, 'a', encoding='utf-8', newline='\n') as f:
                f.write('[draw] a lot\n' * 60000 + "x: Entering state 'setup:or")
            self.assertEqual(log.read(), ('activity:in_world', 'city', 1), 'half a line waits for its other half')
            with open(path, 'a', encoding='utf-8', newline='\n') as f:
                f.write("bit' for\n" + line)
            self.assertEqual(log.read(), ('activity:in_world', 'city', 2), 'away and back in no time')
            path.write_text("x: Entering state 'bootflow:start' for\n", encoding='utf-8', newline='\n')
            self.assertEqual(log.read()[0], 'bootflow:start', 'another game')


if __name__ == '__main__':
    unittest.main()
