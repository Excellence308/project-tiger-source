// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// A wall is where the player gets ahead at less than half of walking speed; they may slide along it. At its top they walk on by themselves.
'use strict';

let stuck = 0, last = 0;

mod.on('draw', () => {
    const t = mod.now(), passed = Math.min(0.1, t - last), held = mod.input.held;
    last = t;
    const body = mod.game.where === 'world' && !mod.game.inMenu && held('forward') && held('jump') ? mod.player.body() : undefined;
    const turn = body && body.heading * Math.PI / 180;
    stuck = body && body.vx * Math.cos(turn) + body.vy * Math.sin(turn) < 2.5 ? stuck + passed : 0;
    if (stuck > 0.15 && body.vz < mod.settings.speed) mod.player.push(0, 0, mod.settings.speed - body.vz);
});
