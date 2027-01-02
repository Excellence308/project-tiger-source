// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The clock starts at the first gate and stops at the last. The marker at the top shows which way the next one is.
'use strict';

const two = n => String(Math.floor(n)).padStart(2, '0');
const show = s => two(s / 60) + ':' + two(s % 60) + '.' + Math.floor(s * 10 % 10);
let gates = [], next = 0, from = 0, best, note = '', until = 0, away = false; // away: left the last gate set, so that setting it doesn't start

function say(text, hertz) {
    note = text;
    until = mod.now() + 4;
    mod.sound.tone(hertz, 150, 50);
}
mod.on('key', ev => {
    const gate = ev.key === mod.settings.gate;
    if ((!gate && ev.key !== mod.settings.clear) || mod.game.where !== 'world' || mod.game.inMenu) return;
    if (!ev.down || ev.repeat) return true;
    const body = mod.player.body();
    best = undefined;
    next = 0;
    away = false;
    if (!gate) {
        gates = [];
        say('Course cleared', 300);
    } else if (body && gates.length < 30) {
        gates.push(body);
        say('Gate ' + gates.length + (gates.length > 1 ? ': go back to the first to start' : ''), 600);
    }
    return true;
});
mod.on('game', () => { if (mod.game.where !== 'world') gates = [], next = 0, best = undefined; });
mod.on('draw', () => {
    const body = mod.game.where === 'world' && !mod.game.inMenu ? mod.player.body() : undefined;
    if (!body) return;
    const { w, scale } = mod.draw.size(), size = 26 * scale, t = mod.now();
    const middle = (text, y, colour) => mod.draw.text((w - mod.draw.width(size, text)) / 2, y * scale, size, colour, text);
    if (gates.length > 1) {
        const goal = gates[next], far = Math.hypot(goal.x - body.x, goal.y - body.y, goal.z - body.z);
        const turn = ((Math.atan2(goal.y - body.y, goal.x - body.x) * 180 / Math.PI - body.heading + 900) % 360) - 180;
        if (far > mod.settings.wide) away = true;
        else if (away) {
            if (!next) from = t;
            if (++next === gates.length) {
                const time = t - from, record = best === undefined || time < best;
                if (record) best = time;
                next = 0;
                away = false;
                say(show(time) + (record ? '   your best' : '   best ' + show(best)), 1050);
            } else say(next === 1 ? 'Go!' : 'Gate ' + next + '   ' + show(t - from), 800);
        }
        const x = w / 2 - Math.max(-90, Math.min(90, turn)) / 90 * 240 * scale;
        mod.draw.rect(w / 2 - 240 * scale, 176 * scale, 480 * scale, 2 * scale, 0xffffff60);
        mod.draw.rect(x - 5 * scale, 170 * scale, 10 * scale, 14 * scale, 0xffe066ff, 4 * scale);
        middle((next ? show(t - from) + '   gate ' : 'start: gate ') + (next + 1) + ' of ' + gates.length + '   ' + Math.round(far) + ' m', 190, 0xffffffff);
    }
    if (t < until) middle(note, 226, 0xffe066ff);
});
