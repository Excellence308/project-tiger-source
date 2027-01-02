// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// It lies over the game's own mark, which is a little below the middle of the picture; it doesn't know what is behind it.
'use strict';

const COLOURS = { White: 0xffffffff, Green: 0x50ff70ff, Yellow: 0xffe850ff, Cyan: 0x50f0ffff, Red: 0xff5040ff };

mod.on('draw', () => {
    if (mod.game.where !== 'world' || mod.game.inMenu || (mod.settings.aim && mod.input.held('aim'))) return;
    const { w, h, scale } = mod.draw.size(), x = w / 2, y = h * mod.settings.height / 100, long = mod.settings.size * scale, thick = Math.max(2, 2 * scale);
    const colour = COLOURS[mod.settings.colour], bar = (a, b, c, d) => {
        mod.draw.rect(a - 1, b - 1, c + 2, d + 2, 0x00000090);
        mod.draw.rect(a, b, c, d, colour);
    };
    if (mod.settings.shape !== 'Cross') {
        const dot = mod.settings.shape === 'Dot' ? long / 2 : thick * 1.5;
        mod.draw.rect(x - dot / 2, y - dot / 2, dot, dot, colour, dot / 2);
    }
    if (mod.settings.shape === 'Dot') return;
    const gap = long * 0.4;
    bar(x - gap - long, y - thick / 2, long, thick);
    bar(x + gap, y - thick / 2, long, thick);
    bar(x - thick / 2, y - gap - long, thick, long);
    bar(x - thick / 2, y + gap, thick, long);
});
