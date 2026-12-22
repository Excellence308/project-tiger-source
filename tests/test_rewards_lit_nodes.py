# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
"""gen_rewards_tables.lit_from_start on synthetic nodes: only a free perk with no choice about it."""
import importlib.util
import unittest
from pathlib import Path

path = Path(__file__).resolve().parents[1] / 'tools' / 'rewards_tables' / 'gen_rewards_tables.py'
spec = importlib.util.spec_from_file_location('gen_rewards_tables', path)
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)


def node(column=0, need=None, steps=1, **extra):
    return dict({'column': column, 'steps': [{'activationRequirement': dict(need or {})}] * steps}, **extra)


class LitFromStart(unittest.TestCase):
    def test_a_free_perk_with_no_choice_is_lit(self):
        self.assertTrue(gen.lit_from_start(node()))
        self.assertTrue(gen.lit_from_start(node(column=-1)))

    def test_anything_earned_or_chosen_is_not(self):
        for n in (node(column=1), node(steps=2), node(need={'gridLevel': 1}),
                  node(need={'materialRequirementHashes': [1]}), node(prerequisiteNodeIndexes=[0]),
                  node(exlusiveWithNodes=[1]), node(isRandom=True), node(isRandomRepurchasable=True),
                  node(lastStepRepeats=True)):
            self.assertFalse(gen.lit_from_start(n), n)


if __name__ == '__main__':
    unittest.main()
