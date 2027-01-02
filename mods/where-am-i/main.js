// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The same numbers the testers use. Only your own place: nothing about anyone else.
'use strict';

let note = 0;
const line = b => b.x.toFixed(1) + '  ' + b.y.toFixed(1) + '  ' + b.z.toFixed(1) + '   facing ' + Math.round((b.heading + 360) % 360) + '°';

mod.on('key', ev => {
    if (ev.key !== mod.settings.log || mod.game.where !== 'world' || mod.game.inMenu) return;
    const body = ev.down && !ev.repeat ? mod.player.body() : undefined;
    if (body) {
        mod.log('here: ' + line(body));
        note = mod.now() + 2;
    }
    return true;
});
mod.on('draw', () => {
    const body = mod.game.where === 'world' && !mod.game.inMenu ? mod.player.body() : undefined;
    if (!body) return;
    const { w, h, scale } = mod.draw.size(), size = 18 * scale, text = mod.now() < note ? 'Written into the log' : line(body);
    const wide = mod.draw.width(size, text) + 20 * scale;
    mod.draw.rect(w - wide - 12 * scale, h - 66 * scale, wide, 30 * scale, 0x00000080, 6 * scale);
    mod.draw.text(w - wide - 2 * scale, h - 60 * scale, size, 0xffffffff, text);
});
