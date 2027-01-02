// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Falls that hurt still hurt.
'use strict';

let fall = 0;

mod.on('draw', () => {
    const body = mod.game.where === 'world' ? mod.player.body() : undefined;
    if (!body) { fall = 0; return; }
    if (fall < -4 && body.vz > -1) {
        if (!mod.input.held('crouch')) mod.player.push(0, 0, Math.min(25, -fall * mod.settings.bounce / 100));
        fall = 0;
    } else {
        fall = Math.min(body.vz, 0);
    }
});
