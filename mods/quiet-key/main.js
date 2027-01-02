// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// On top of the game's own volume in F10, which stays as it is.
'use strict';

let quiet = false, now = 100, note = 0;

function set() {
    const away = mod.settings.orbit && mod.game.where !== 'world';
    const want = quiet ? mod.settings.level : away ? 50 : 100;
    if (want !== now) mod.sound.volume(now = want);
}
mod.on('key', ev => {
    if (ev.key !== mod.settings.key || mod.game.where === 'title') return;
    if (ev.down && !ev.repeat) {
        quiet = !quiet;
        note = mod.now() + 2;
        set();
    }
    return true;
});
mod.on('game', set);
mod.on('settings', set);
mod.on('draw', () => {
    if (!quiet && mod.now() > note) return;
    const { w, scale } = mod.draw.size(), text = quiet ? 'Quiet (' + mod.keyName('key') + ')' : 'Sound back';
    mod.draw.text((w - mod.draw.width(18 * scale, text)) / 2, 110 * scale, 18 * scale, 0xffe066ff, text);
});
