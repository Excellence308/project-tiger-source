# SPDX-License-Identifier: GPL-2.0-or-later
"""How many bots the game stands (lab/crucible-bots/bodylab/phantom.py, actions.py). Offline: the game is made up."""
import sys
import unittest
from pathlib import Path
from unittest import mock

BODYLAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
sys.path.insert(0, str(BODYLAB))
try:
    import actions
    import phantom
finally:
    sys.path.remove(str(BODYLAB))


class Limits(unittest.TestCase):
    def add(self, index, used=0b1, answer=5):
        """add_bot, with a game that has these seats taken and gives that answer; what it did to the new player."""
        with mock.patch.object(phantom, 'players', return_value={'bits': hex(used)}), mock.patch.object(phantom, 'build_record', return_value=(b'', '', None)), \
                mock.patch.object(phantom, 'add_live', return_value=answer) as asked, mock.patch.object(phantom, 'dress') as dress, mock.patch.object(phantom, 'spawn_body') as body, \
                mock.patch.object(phantom.yourprompts, 'install') as prompts:
            self.asked, self.dress, self.body, self.prompts = asked, dress, body, prompts
            return phantom.add_bot(None, lambda text: None, index)

    def test_the_first_free_seat(self):
        self.assertEqual(self.add(None, used=0b111), 3)
        self.assertTrue(self.dress.called and self.body.called and self.prompts.called)

    def test_no_more_than_the_game_stands(self):
        self.assertEqual(self.add(phantom.MOST), phantom.MOST)
        for index, used in ((phantom.MOST + 1, 0b1), (0, 0b1), (None, (1 << phantom.SEATS) - 1)):
            with self.assertRaises(OSError):
                self.add(index, used)
            self.assertFalse(self.asked.called, 'the game is not even asked')

    def test_a_player_the_game_refused_is_not_dressed(self):
        with self.assertRaises(OSError):
            self.add(4, answer=0xFFFFFFFF)
        self.assertFalse(self.dress.called or self.body.called, 'there is nobody there: that would write past the table')

    def test_the_controls_have_room_for_all(self):
        for bodies in (1, 15, 16, phantom.MOST):
            last = 0x40 + (bodies - 1) * 0x100 + 0x100        # where the words of the last one end
            self.assertGreaterEqual(actions.page_for(bodies), last, bodies)
            self.assertEqual(actions.page_for(bodies) % 0x1000, 0)


if __name__ == '__main__':
    unittest.main()
