// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The view comes near in a moment and goes back as quickly; nothing else of the game knows (native/src/d1mouse.c, zoom_fov).
'use strict';

let on = false, now = 1, last = 0;
const playing = () => mod.game.where === 'world' && !mod.game.inMenu;

mod.on('key', ev => {
    if (ev.key !== mod.settings.zoom || (!on && !playing())) return;
    if (!ev.repeat) on = mod.settings.hold ? ev.down : ev.down ? !on : on;
    return true;
});
mod.on('game', () => { if (!playing()) on = false; });
mod.on('draw', () => {
    const want = on ? mod.settings.times : 1, t = mod.now(), part = Math.min(1, (t - last) * 14);
    last = t;
    if (now === want) return;
    now += (want - now) * part;
    if (Math.abs(want - now) < 0.02) now = want;
    mod.camera.zoom(now);
});
