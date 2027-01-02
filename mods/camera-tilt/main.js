// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Only the picture turns: aiming and walking are the game's own.
'use strict';

const FIXED = { 'A little crooked': 8, 'On its side': 90, 'Upside down': 180 };
let tilt = 0, facing, last = 0;

mod.on('draw', () => {
    const t = mod.now(), passed = Math.min(0.1, t - last), body = mod.game.where === 'world' ? mod.player.body() : undefined;
    last = t;
    let want = 0;
    if (body && FIXED[mod.settings.way]) want = FIXED[mod.settings.way];
    else if (body && passed > 0) {
        const turned = facing === undefined ? 0 : ((body.heading - facing + 540) % 360) - 180; // against the clock
        want = Math.max(-1, Math.min(1, -turned / passed / 180)) * mod.settings.most;
    }
    facing = body && body.heading;
    const next = FIXED[mod.settings.way] ? want : tilt + (want - tilt) * Math.min(1, passed * 6);
    const now = Math.abs(next) < 0.05 ? 0 : next;
    if (now !== tilt) mod.camera.tilt(now);
    tilt = now;
});
