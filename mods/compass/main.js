// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The game names no north of its own: here it is the direction in which y grows, the same on every map and for everyone.
'use strict';

const MARKS = { 0: 'N', 45: 'NE', 90: 'E', 135: 'SE', 180: 'S', 225: 'SW', 270: 'W', 315: 'NW' };
const VIEW = 120; // degrees from end to end

mod.on('draw', () => {
    const body = mod.game.where === 'world' && !mod.game.inMenu ? mod.player.body() : undefined;
    if (!body) return;
    const size = mod.draw.size(), scale = size.scale * (mod.settings.size === 'Large' ? 1.5 : 1);
    const wide = 480 * scale, left = (size.w - wide) / 2, y = 14 * size.scale, way = (450 - body.heading) % 360;
    mod.draw.rect(left, y, wide, 34 * scale, 0x00000070, 6 * scale);
    for (let at = 0; at < 360; at += 15) {
        const off = ((at - way + 540) % 360) - 180;
        if (Math.abs(off) > VIEW / 2 - 4) continue;
        const x = size.w / 2 + off / VIEW * wide, name = MARKS[at];
        if (name) mod.draw.text(x - mod.draw.width(18 * scale, name) / 2, y + 7 * scale, 18 * scale, name === 'N' ? 0xff7060ff : 0xffffffff, name);
        else mod.draw.rect(x - scale / 2, y + 12 * scale, scale, 10 * scale, 0xffffff90);
    }
    mod.draw.rect(size.w / 2 - scale, y + 30 * scale, 2 * scale, 10 * scale, 0xffe066ff);
});
