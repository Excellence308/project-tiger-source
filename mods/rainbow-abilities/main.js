// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Only you see it. With Ability colours on as well, the one that asked last has them.
'use strict';

let last = 0;

mod.on('draw', () => {
    if (mod.game.where !== 'world' || mod.now() < last + 0.05) return;
    last = mod.now();
    const at = last / mod.settings.round * 6, part = n => Math.round(255 * Math.max(0, Math.min(1, Math.abs((at + n) % 6 - 3) - 1)));
    mod.hud.abilityColour(part(0) * 65536 + part(4) * 256 + part(2));
});
