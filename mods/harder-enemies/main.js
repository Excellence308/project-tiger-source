// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Hits between players stay as they are. With Easier enemies on as well, the one switched on last counts.
'use strict';

const SET = { 'Hard': [75, 150], 'Very hard': [50, 250], 'Glass: both hit hard': [300, 400] };
let since = 0, was = '';

function set() {
    const fixed = SET[mod.settings.how], playing = mod.game.where === 'world';
    if (playing && was !== 'world') since = mod.now();
    was = mod.game.where;
    const minutes = playing ? Math.floor((mod.now() - since) / 60) : 0;
    const [dealt, taken] = fixed || [Math.max(40, 100 - 3 * minutes), Math.min(400, 100 + 15 * minutes)];
    if (dealt + ' ' + taken === now) return;
    now = dealt + ' ' + taken;
    mod.player.damage(dealt, taken);
}
let now = '';
mod.on('game', set);
mod.on('settings', set);
mod.every(1, set);
set();
mod.on('draw', () => {
    if (SET[mod.settings.how] || mod.game.where !== 'world' || mod.game.inMenu) return;
    const { w, scale } = mod.draw.size(), text = 'Enemies hit for ' + now.split(' ')[1] + '%';
    mod.draw.text(w - mod.draw.width(16 * scale, text) - 20 * scale, 110 * scale, 16 * scale, 0xff9080ff, text);
});
