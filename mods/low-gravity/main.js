// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Only your own Guardian's: enemies and everybody else fall as ever. A long fall still hurts when you land fast.
'use strict';

const PULL = { 'Feather': 6, 'Moon': 17, 'Half': 50, 'Twice as heavy': 200 };
let now = 100;

function set() {
    const want = mod.game.where === 'world' ? PULL[mod.settings.pull] : 100;
    if (want !== now) mod.player.gravity(now = want);
}
mod.on('game', set);
mod.on('settings', set);
