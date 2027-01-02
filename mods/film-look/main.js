// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The HUD is the game's own and comes back with the same key. The bars are black rectangles over the picture.
'use strict';

const SHAPES = { 'Cinema': 2.39, 'Square': 1, 'Tall, for a phone': 9 / 16 };
let on = false;

function set(to) {
    if (on === to) return;
    on = to;
    mod.hud.show(!on);
}
mod.on('key', ev => {
    if (ev.key !== mod.settings.toggle || (!on && (mod.game.where !== 'world' || mod.game.inMenu))) return;
    if (ev.down && !ev.repeat) set(!on);
    return true;
});
mod.on('game', () => { if (mod.game.where !== 'world') set(false); });
mod.on('draw', () => {
    const shape = SHAPES[mod.settings.bars];
    if (!on || mod.game.inMenu || !shape) return;
    const { w, h } = mod.draw.size();
    const down = Math.round((h - w / shape) / 2), across = Math.round((w - h * shape) / 2);
    if (down > 0) for (const y of [0, h - down]) mod.draw.rect(0, y, w, down, 0x000000ff);
    if (across > 0) for (const x of [0, w - across]) mod.draw.rect(x, 0, across, h, 0x000000ff);
});
