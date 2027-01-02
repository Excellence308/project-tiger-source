// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The frame display in F10 tells how many frames there are; this one shows how evenly they come.
'use strict';

const KEEP = 240, TALL = 60; // frames, and the height of 50 ms
const times = [];
let last = 0, text = '', next = 0;

mod.on('draw', () => {
    const t = mod.now(), { w, h, scale } = mod.draw.size();
    if (last && t > last) times.push((t - last) * 1000);
    last = t;
    if (times.length > KEEP) times.shift();
    if (times.length < 2) return;
    if (t >= next) { // the numbers twice a second, to be read
        const slow = [...times].sort((a, b) => b - a), worst = slow.slice(0, Math.max(1, Math.round(times.length / 100)));
        const mean = a => a.reduce((s, v) => s + v, 0) / a.length;
        text = Math.round(1000 / mean(times)) + ' fps   slowest 1%: ' + Math.round(1000 / mean(worst)) + '   longest ' + slow[0].toFixed(0) + ' ms';
        next = t + 0.5;
    }
    const wide = KEEP * 1.5 * scale, tall = TALL * scale, right = mod.settings.corner !== 'Top left';
    const x = right ? w - wide - 20 * scale : 20 * scale, y = mod.settings.corner === 'Bottom right' ? h - tall - 70 * scale : 20 * scale;
    mod.draw.rect(x - 6 * scale, y - 6 * scale, wide + 12 * scale, tall + 32 * scale, 0x00000090, 6 * scale);
    times.forEach((ms, i) => {
        const high = Math.min(1, ms / 50) * tall;
        mod.draw.rect(x + i * 1.5 * scale, y + tall - high, 1.5 * scale, high, ms < 17.5 ? 0x70d070ff : ms < 34 ? 0xffe066ff : 0xff5c5cff);
    });
    mod.draw.text(x, y + tall + 4 * scale, 16 * scale, 0xffffffff, text);
});
