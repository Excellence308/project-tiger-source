// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The PC's own clock. How long you have played is counted from when the mod started.
'use strict';

const EVERY = { 'Every 30 minutes': 30, 'Every hour': 60, 'Every 2 hours': 120 };
let begun, told = 0, note = 0;

mod.on('draw', () => {
    if (begun === undefined) begun = mod.now();
    const { w, h, scale } = mod.draw.size(), now = mod.clock(), minutes = Math.floor((mod.now() - begun) / 60), every = EVERY[mod.settings.rest];
    if (!now) return;
    const twelve = mod.settings.hours === '12 hours', two = n => String(n).padStart(2, '0');
    let text = (twelve ? (now.hour + 11) % 12 + 1 : two(now.hour)) + ':' + two(now.minute) + (twelve ? now.hour < 12 ? ' am' : ' pm' : '');
    if (mod.settings.played) text += '   ' + Math.floor(minutes / 60) + ':' + two(minutes % 60) + ' played';
    mod.draw.text(w - mod.draw.width(16 * scale, text) - 16 * scale, h - 28 * scale, 16 * scale, 0xffffffb0, text);
    if (every && minutes >= every && Math.floor(minutes / every) > told) {
        told = Math.floor(minutes / every);
        note = mod.now() + 12;
        mod.sound.tone(520, 250, 30);
    }
    if (mod.now() > note) return;
    const rest = 'You have played for ' + minutes + ' minutes. Time to stretch?', size = 24 * scale, wide = mod.draw.width(size, rest) + 40 * scale;
    mod.draw.rect((w - wide) / 2, h * 0.2, wide, 48 * scale, 0x000000b0, 8 * scale);
    mod.draw.text((w - wide) / 2 + 20 * scale, h * 0.2 + 11 * scale, size, 0xffe066ff, rest);
});
