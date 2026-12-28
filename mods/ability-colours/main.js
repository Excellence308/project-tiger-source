// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Your grenade and melee boxes in your subclass's colour, as Destiny 2 has them.
'use strict';

const COLOURS = { arc: 0x4ca3b2, solar: 0xd25a1c, void: 0x75488a };
let shown;

function update() {
    const colour = COLOURS[mod.game.element]; // none while the element isn't known: the game's own
    if (colour === shown) return;
    shown = colour;
    mod.hud.abilityColour(colour);
}

mod.on('game', update);
update();
