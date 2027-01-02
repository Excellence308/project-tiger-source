// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// It holds the buttons the player would hold, so the run is the game's own. On a Sparrow it holds the same buttons.
'use strict';

let on = false;
const playing = () => mod.game.where === 'world' && !mod.game.inMenu;

function set(to) {
    if (on === to) return;
    on = to;
    hold();
}
function hold() {
    mod.input.hold(...(on ? mod.settings.sprint ? ['forward', 'sprint'] : ['forward'] : []));
}
mod.on('key', ev => {
    if (ev.key !== mod.settings.run || (!on && !playing())) return;
    if (ev.down && !ev.repeat) set(!on);
    return true;
});
mod.on('game', () => { if (!playing()) set(false); });
mod.on('settings', () => { if (on) hold(); });
mod.on('draw', () => { if (on && mod.input.held('back')) set(false); });
