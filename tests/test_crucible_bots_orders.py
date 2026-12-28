# SPDX-License-Identifier: GPL-2.0-or-later
"""What the bots tell the match's host (session.order in lab/crucible-bots/bodylab): the host takes the file away while they write."""
import builtins
import os
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

BODYLAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
with mock.patch.object(sys, 'path', [str(BODYLAB), *sys.path]):
    import brain
    import session


class Shut:
    """open() that is refused `times` times for this file."""

    def __init__(self, path, times):
        self.path, self.left, self.real = str(path), times, builtins.open

    def __call__(self, file, *a, **k):
        if str(file) == self.path and self.left:
            self.left -= 1
            raise PermissionError(13, 'Permission denied', self.path)
        return self.real(file, *a, **k)


class Orders(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.control = Path(folder.name) / 'ah-control.txt'

    def test_a_file_that_is_shut_for_a_moment(self):
        with mock.patch('builtins.open', Shut(self.control, 3)):
            session.order(self.control, 'one\n')
        session.order(self.control, 'two\n')
        self.assertEqual(self.control.read_text(), 'one\ntwo\n')

    def test_a_file_that_stays_shut(self):
        with mock.patch('builtins.open', Shut(self.control, 10 ** 6)), self.assertRaises(PermissionError):
            session.order(self.control, 'one\n', wait=0.05)

    def test_a_kill_the_host_does_not_get_ends_nobody(self):
        said = []
        with mock.patch.object(brain, '_control_file', lambda: str(self.control)):
            brain.match_report(3, [7, 9], said.append)
            self.assertEqual(self.control.read_text(), f'crucible-bot-report {brain.BOT_ID | 3:#x} 7 9\n')
            with mock.patch.object(session, 'order', side_effect=PermissionError(13, 'Permission denied')):
                brain.match_report(3, [7], said.append)
        self.assertEqual(len(said), 1)
        self.assertIn('did not get the report', said[0])

    def test_everybody_joins_in_one_piece(self):
        with mock.patch.object(brain, '_control_file', lambda: str(self.control)), mock.patch.object(brain, 'PVE_ONLY', False):
            brain.match_join([1, 2, 3], lambda m: None)
        lines = self.control.read_text().splitlines()
        self.assertEqual([line.split()[1] for line in lines], [f'{brain.BOT_ID | i:#x}' for i in (1, 3, 2)])
        self.assertTrue(all(line.startswith('crucible-bot-join ') and len(line.split()) == 3 for line in lines))

    def test_while_the_host_takes_it_away(self):
        """As the host does: it renames the file, reads it and deletes it, over and over."""
        taken, got, done = self.control.with_suffix('.taken'), [], threading.Event()

        def host():
            last = False
            while not last:
                last = done.is_set()
                try:
                    os.replace(self.control, taken)
                    got.extend(taken.read_text().splitlines())
                    os.remove(taken)
                except OSError:
                    pass
        t = threading.Thread(target=host)
        t.start()
        try:
            for i in range(400):
                session.order(self.control, f'{i}\n')
        finally:
            done.set()
            t.join()
        if self.control.exists():
            got.extend(self.control.read_text().splitlines())
        self.assertEqual(len(got), len(set(got)))
        if os.name == 'nt':                  # (elsewhere the host can take a file somebody still writes to, and that line with it)
            self.assertEqual(sorted(map(int, got)), list(range(400)))


if __name__ == '__main__':
    unittest.main()
