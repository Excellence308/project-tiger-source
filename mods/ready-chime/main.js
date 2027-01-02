// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The notes are made by the mod itself. They sound when your Guardian stands in the world.
'use strict';

const NOTES = [523, 659, 784];
let since, left = [], at = 0;

mod.on('game', () => {
    const where = mod.game.where;
    if (where === 'loading') since = since === undefined ? mod.now() : since;
    else {
        const ready = where === 'world' || (where === 'orbit' && mod.settings.orbit);
        if (ready && since !== undefined && mod.now() - since >= mod.settings.wait) left = [...NOTES];
        since = undefined;
    }
});
mod.on('draw', () => {
    if (!left.length || mod.now() < at) return;
    mod.sound.tone(left.shift(), 180, mod.settings.loud);
    at = mod.now() + 0.17;
});
