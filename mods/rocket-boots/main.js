// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Works over every class's own jump. The bar in the middle of the screen is the tank.
'use strict';

let held = 0, tank = 1, last = 0; // tank: 0 to 1

mod.on('draw', () => {
    const t = mod.now(), passed = Math.min(0.1, t - last), body = mod.game.where === 'world' && !mod.game.inMenu ? mod.player.body() : undefined;
    last = t;
    if (!body) return;
    held = mod.input.held('jump') ? held + passed : 0;
    if (held > 0.3 && tank > 0) {
        tank = Math.max(0, tank - passed / mod.settings.tank);
        if (body.vz < mod.settings.power) mod.player.push(0, 0, Math.min(mod.settings.power - body.vz, 40 * passed));
    } else if (Math.abs(body.vz) < 0.2) {
        tank = Math.min(1, tank + passed);
    }
    if (tank === 1) return;
    const { w, h, scale } = mod.draw.size(), wide = 120 * scale, x = (w - wide) / 2, y = h * 0.62;
    mod.draw.rect(x, y, wide, 6 * scale, 0x00000090, 3 * scale);
    mod.draw.rect(x, y, wide * tank, 6 * scale, tank > 0.25 ? 0xffb040ff : 0xff5040ff, 3 * scale);
});
