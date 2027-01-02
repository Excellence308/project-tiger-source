// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The buttons simply do nothing. Your gear and your level stay as they are.
'use strict';

let air = false, still = 0, last = 0, now = '';

mod.on('draw', () => {
    const t = mod.now(), body = mod.game.where === 'world' ? mod.player.body() : undefined;
    if (body && Math.abs(body.vz) > 2) air = true;
    still = body && Math.abs(body.vz) < 0.3 ? still + t - last : 0;
    if (still > 0.15 || !body) air = false; // longer than the top of a jump
    last = t;
    const off = mod.game.where !== 'world' ? [] : ['grenade', 'melee'];
    if (air && mod.settings.jump) off.push('jump');
    if (off.length && mod.settings.sprint) off.push('sprint');
    if (off.join() === now) return;
    now = off.join();
    mod.input.block(...off);
});
