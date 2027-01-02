// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// It fills the same way a picked up box of ammunition does, and only after you have fired.
'use strict';

let fired = false, next = 0;

mod.on('draw', () => {
    if (mod.game.where !== 'world') return;
    fired = fired || mod.input.held('fire');
    if (!fired || mod.now() < next) return;
    fired = false;
    next = mod.now() + mod.settings.every;
    mod.player.ammo();
});
