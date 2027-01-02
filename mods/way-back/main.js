// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The mark counts for this place only: it is gone when you leave it. In a mission with others you come back alone.
'use strict';

let place, note = 0, text = '';

function say(words) {
    text = words;
    note = mod.now() + 2;
}
mod.on('key', ev => {
    const mark = ev.key === mod.settings.mark;
    if ((!mark && ev.key !== mod.settings.back) || mod.game.where !== 'world' || mod.game.inMenu) return;
    if (!ev.down || ev.repeat) return true;
    const body = mod.player.body();
    if (mark) {
        place = body || place;
        say(body ? 'Marked' : 'Not now');
    } else if (!place) say('Nothing marked yet: ' + mod.keyName('mark'));
    else if (body && mod.player.place(place.x, place.y, place.z)) say('Back');
    return true;
});
mod.on('game', () => { if (mod.game.where !== 'world') place = undefined; });
mod.on('draw', () => {
    if (mod.now() > note) return;
    const { w, h, scale } = mod.draw.size();
    mod.draw.text((w - mod.draw.width(20 * scale, text)) / 2, h * 0.7, 20 * scale, 0xffffffff, text);
});
