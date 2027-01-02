// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// It goes on while you are in a menu, and while the next place loads.
'use strict';

let from = 0, stopped = 0, state = 'clear', was = '';

const two = n => String(Math.floor(n)).padStart(2, '0');
const show = s => (s >= 3600 ? Math.floor(s / 3600) + ':' : '') + two(s / 60 % 60) + ':' + two(s % 60) + '.' + Math.floor(s * 10 % 10);
function start() {
    from = mod.now();
    state = 'running';
}
mod.on('key', ev => {
    if (ev.key !== mod.settings.key || mod.game.where !== 'world') return;
    if (!ev.down || ev.repeat) return true;
    if (state === 'clear') start();
    else if (state === 'running') {
        stopped = mod.now() - from;
        state = 'stopped';
    } else state = 'clear';
    return true;
});
mod.on('game', () => {
    if (mod.settings.arrive && mod.game.where === 'world' && was !== 'world') start();
    was = mod.game.where;
});
mod.on('draw', () => {
    if (state === 'clear') return;
    const { w, scale } = mod.draw.size(), size = 28 * scale, text = show(state === 'running' ? mod.now() - from : stopped);
    const wide = mod.draw.width(size, text) + 24 * scale;
    mod.draw.rect((w - wide) / 2, 60 * scale, wide, 42 * scale, 0x00000080, 6 * scale);
    mod.draw.text((w - wide) / 2 + 12 * scale, 66 * scale, size, state === 'running' ? 0xffffffff : 0xffe066ff, text);
});
