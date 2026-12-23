# SPDX-License-Identifier: GPL-2.0-or-later
import importlib.util
from pathlib import Path
import unittest
from unittest import mock
from contextlib import redirect_stdout
from io import StringIO

spec = importlib.util.spec_from_file_location('frames', Path(__file__).parents[1] / 'tools/ps4_setup/d1-frames.py')
F = importlib.util.module_from_spec(spec)
spec.loader.exec_module(F)


def entry(h, kind, sub, body, bits):
    return {'hash': h, 'i8': kind, 'sub': sub, 'body': body, 'body_bits': bits}


class Compare(unittest.TestCase):
    def test_compare_names_one_sided_rows_and_counts_differing_bodies_by_group_and_kind(self):
        # F40: the same squad, 3 bits with its B-presence bit and 2 without.
        a = {'entries': [entry('0xfc0e45a3', 1, 36, '80', 3), entry('0xfc0e45a3', 1, 37, '80', 3),
                         entry('0xfc0e45a3', 29, 120, 'f000000000', 35)]}
        b = {'entries': [entry('0xfc0e45a3', 1, 36, '80', 2), entry('0xfc0e45a3', 1, 37, '80', 2),
                         entry('0x992bb471', 6, 1, 'e0', 9)]}
        only_a, only_b, diff, example = F.compare(a, b)
        self.assertEqual(only_a, [(0xfc0e45a3, 29, 120)])
        self.assertEqual(only_b, [(0x992bb471, 6, 1)])
        self.assertEqual(dict(diff), {(0xfc0e45a3, 1): 2})
        self.assertEqual(example[(0xfc0e45a3, 1)], ((0xfc0e45a3, 1, 36), 3, 2))

    def test_equal_width_different_payload_and_unchanged_row(self):
        a = {'entries': [entry(1, 2, 3, '40', 2), entry(1, 2, 4, '00', 2)]}
        b = {'entries': [entry(1, 2, 4, '00', 2), entry(1, 2, 3, '80', 2)]}
        only_a, only_b, changes, examples = F.compare(a, b)
        self.assertEqual((only_a, only_b), ([], []))
        self.assertEqual(dict(changes), {(1, 2): 1})
        self.assertEqual(examples[(1, 2)], ((1, 2, 3), 2, 2))

    def test_values_reports_selected_row_transitions_including_zero(self):
        rows = [entry(1, 2, 3, '01', 8), entry(9, 2, 3, 'ff', 8),
                entry(1, 4, 3, 'ee', 8)]
        dump = [({}, {'stamp': n, 'entries': es}) for n, es in
                [(10, rows), (11, rows[:1]), (12, [entry(1, 2, 3, '02', 8)])]]
        images = {'01': {'image': 0}, '02': {'image': 7}}
        output = StringIO()
        with mock.patch.object(F, 'load', return_value=dump), \
             mock.patch.object(F.srcp, 'sensor_values', return_value=images) as decode, \
             mock.patch.object(F.sys, 'argv', ['frames', 'values', 'synthetic', '--group',
                                                '1', '--kind', '2', '--tag', '5']), \
             redirect_stdout(output):
            F.main()
        decode.assert_called_once_with(5, ['01', '01', '02'])
        self.assertEqual([line.split() for line in output.getvalue().splitlines()], [
            ['frame', '0', 'stamp', '10', '0x00000001/0x2/3', '0'],
            ['frame', '2', 'stamp', '12', '0x00000001/0x2/3', '7'],
        ])

    def test_first_full_naming_skips_deltas_and_other_groups(self):
        dump = [({}, {'init': False, 'entries': [entry('0x1', 1, 0, '', 2)]}),
                ({}, {'init': True, 'entries': [entry('0x2', 1, 0, '', 2)]}),
                ({}, None),
                ({'n': 3}, {'init': True, 'entries': [entry('0x1', 1, 0, '', 2)]})]
        dump.append(({'n': 4}, dump[-1][1]))
        self.assertEqual(F.first_full_naming(dump, 1)[0], {'n': 3})
        self.assertEqual(F.first_full_naming(dump, 9), (None, None))


if __name__ == '__main__':
    unittest.main()
