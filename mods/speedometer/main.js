// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Falling counts too: the speed is that of the whole body.
'use strict';

const UNITS = { 'km/h': 3.6, 'mph': 2.23694, 'm/s': 1 };
let top = 0;

mod.on('game', () => { if (mod.game.where !== 'world') top = 0; });
mod.on('draw', () => {
    const body = mod.game.where === 'world' && !mod.game.inMenu ? mod.player.body() : undefined;
    if (!body) return;
    const speed = Math.hypot(body.vx, body.vy, body.vz), { w, h, scale } = mod.draw.size(), size = 30 * scale;
    top = Math.max(top, speed);
    const show = v => Math.round(v * UNITS[mod.settings.unit]), text = show(speed) + ' ' + mod.settings.unit, y = h - 96 * scale;
    const under = 'fastest ' + show(top);
    mod.draw.rect(w / 2 - 80 * scale, y - 8 * scale, 160 * scale, (mod.settings.top ? 66 : 46) * scale, 0x00000080, 6 * scale);
    mod.draw.text((w - mod.draw.width(size, text)) / 2, y, size, 0xffffffff, text);
    if (mod.settings.top) mod.draw.text((w - mod.draw.width(16 * scale, under)) / 2, y + 34 * scale, 16 * scale, 0xb4b4b4ff, under);
});
