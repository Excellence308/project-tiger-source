// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The lines are settings of the mod, so they are kept in the game's own settings folder on your PC and go nowhere else.
'use strict';

const LINES = ['line1', 'line2', 'line3', 'line4', 'line5', 'line6'];
const box = mod.textbox({ max: 60 });
let at = -1; // the line being written

function go(to) {
    if (at >= 0 && box.text !== mod.settings[LINES[at]]) mod.save(LINES[at], box.text);
    at = to;
    if (at >= 0) box.set(mod.settings[LINES[at]]);
    else mod.input.capture(false);
}
mod.on('key', ev => {
    if (at < 0) {
        if (ev.key !== mod.settings.open || mod.game.where === 'title' || mod.game.where === 'loading') return;
        if (ev.down && !ev.repeat && mod.input.capture(true)) go(0);
        return true;
    }
    if (!ev.down) return true;
    if (ev.key === 'escape') go(-1);
    else if (ev.key === 'up') go((at + LINES.length - 1) % LINES.length);
    else if (ev.key === 'down' || ev.key === 'enter') go((at + 1) % LINES.length);
    else box.key(ev);
    return true;
});
mod.on('text', typed => {
    if (at < 0) return;
    box.insert(typed);
    return true;
});
mod.on('draw', () => {
    const lines = LINES.map((key, i) => i === at ? box.text : mod.settings[key]), writing = at >= 0;
    if (!writing && (!mod.settings.show || mod.game.where !== 'world' || mod.game.inMenu || !lines.some(Boolean))) return;
    const { h, scale } = mod.draw.size(), size = 18 * scale, row = 26 * scale, x = 24 * scale, y = h * 0.36;
    const shown = writing ? lines : lines.filter(Boolean);
    const wide = Math.max(writing ? 420 * scale : 0, ...shown.map(s => mod.draw.width(size, s))) + 24 * scale;
    mod.draw.rect(x, y, wide, (shown.length + (writing ? 1 : 0)) * row + 16 * scale, writing ? 0x000000c0 : 0x00000060, 6 * scale);
    shown.forEach((s, i) => mod.draw.text(x + 12 * scale, y + 8 * scale + i * row, size, writing && i !== at ? 0xb4b4b4ff : 0xffffffff, s));
    if (!writing) return;
    mod.draw.rect(x + 12 * scale + mod.draw.width(size, box.before), y + 8 * scale + at * row, 2 * scale, 20 * scale, 0xffe066ff);
    mod.draw.text(x + 12 * scale, y + 12 * scale + LINES.length * row, 14 * scale, 0xb4b4b4ff, 'Up and Down: line   Esc: done');
});
