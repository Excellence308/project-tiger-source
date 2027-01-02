// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// A thin colour over the finished picture, the HUD included.
'use strict';

const COLOURS = { 'Warm': 0xff9933, 'Cold': 0x3388ff, 'Sepia': 0x8a6236, 'Night (less blue)': 0xff6a00, 'Green screen': 0x00cc44, 'Rose': 0xff5599 };

mod.on('draw', () => {
    if (!mod.settings.menus && (mod.game.where !== 'world' || mod.game.inMenu)) return;
    const { w, h } = mod.draw.size();
    mod.draw.rect(0, 0, w, h, COLOURS[mod.settings.filter] * 256 + Math.round(mod.settings.strength * 2.55));
});
