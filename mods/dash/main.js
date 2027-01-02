// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Without a direction it goes the way you look.
'use strict';

let ready = 0;

mod.on('key', ev => {
    if (ev.key !== mod.settings.dash || mod.game.where !== 'world' || mod.game.inMenu) return;
    if (!ev.down || ev.repeat || mod.now() < ready) return true;
    const body = mod.player.body(), held = mod.input.held;
    if (!body) return true;
    const ahead = held('forward') - held('back'), left = held('left') - held('right');
    const way = body.heading * Math.PI / 180 + (ahead || left ? Math.atan2(left, ahead) : 0);
    mod.player.push(Math.cos(way) * mod.settings.strength, Math.sin(way) * mod.settings.strength, 3);
    ready = mod.now() + mod.settings.wait;
    return true;
});
