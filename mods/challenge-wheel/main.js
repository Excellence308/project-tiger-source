// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Each rule is one the other mods have too. The wheel takes its rule back before the next one.
'use strict';

const RULES = [
    ['No grenades, no melee', () => mod.input.block('grenade', 'melee')],
    ['No aiming', () => mod.input.block('aim')],
    ['No sprinting', () => mod.input.block('sprint')],
    ['No jumping', () => mod.input.block('jump')],
    ['Never stand still', () => mod.input.hold('forward')],
    ['Moon gravity', () => mod.player.gravity(17)],
    ['Heavy boots', () => mod.player.gravity(200)],
    ['Enemies hit twice as hard', () => mod.player.damage(100, 200)],
    ['Glass: everybody hits hard', () => mod.player.damage(300, 300)],
    ['Upside down', () => mod.camera.tilt(180)],
    ['On its side', () => mod.camera.tilt(90)],
    ['No HUD', () => mod.hud.show(false)],
];
let rule = -1, until = 0;

function end() {
    if (rule < 0) return;
    rule = -1;
    mod.input.block();
    mod.input.hold();
    mod.player.gravity();
    mod.player.damage(100, 100);
    mod.camera.tilt(0);
    mod.hud.show(true);
}
function spin() {
    const was = rule;
    end();
    do rule = Math.floor(Math.random() * RULES.length); while (rule === was);
    until = mod.now() + mod.settings.lasts * 60;
    RULES[rule][1]();
    mod.sound.tone(700, 120, 40);
}
mod.on('key', ev => {
    if (ev.key !== mod.settings.spin || mod.game.where !== 'world' || mod.game.inMenu) return;
    if (ev.down && !ev.repeat) spin();
    return true;
});
mod.on('game', () => { if (mod.game.where !== 'world') end(); });
mod.on('draw', () => {
    if (rule < 0) return;
    const left = Math.ceil(until - mod.now());
    if (left <= 0) {
        if (mod.settings.again && !mod.game.inMenu) spin();
        else end();
        return;
    }
    const { w, scale } = mod.draw.size(), size = 24 * scale, text = RULES[rule][0] + '   ' + Math.floor(left / 60) + ':' + String(left % 60).padStart(2, '0');
    const wide = mod.draw.width(size, text) + 32 * scale;
    mod.draw.rect((w - wide) / 2, 110 * scale, wide, 42 * scale, 0x000000a0, 8 * scale);
    mod.draw.text((w - wide) / 2 + 16 * scale, 118 * scale, size, 0xffe066ff, text);
});
