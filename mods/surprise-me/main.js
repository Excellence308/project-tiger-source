// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Only what the game would let you into. The places are the ones of Tower travel (tests/test_tower_travel.py checks the names).
'use strict';

const PLACES = {
    patrol: [
        [93, 'Patrol the Cosmodrome'], [96, 'Patrol the Moon'], [97, 'Patrol Venus'], [95, 'Patrol Mars'],
        [94, 'Patrol the Dreadnaught'], [424, 'Patrol the Plaguelands'],
    ],
    strikes: [
        [302, "The Devils' Lair"], [307, 'The Summoning Pits'], [309, 'The Nexus'], [303, 'The Will of Crota'],
        [304, 'Dust Palace'], [305, 'Cerberus Vae III'], [306, 'The Undying Mind'], [310, "Winter's Run"],
        [308, 'The Shadow Thief'], [288, 'Fallen S.A.B.E.R.'], [291, 'The Sunless Cell'], [294, 'Shield Brothers'],
        [297, 'Echo Chamber'], [340, 'Blighted Chalice'], [426, 'The Wretched Eye'], [429, 'Sepiks Perfected'],
        [432, 'The Abomination Heist'],
    ],
    story: [
        [166, 'Restoration'], [168, 'The Dark Within'], [172, 'The Last Array'], [176, "The World's Grave"],
        [178, 'The Sword of Crota'], [180, 'Chamber of Night'], [182, 'Shrine of Oryx'], [189, 'The Archive'],
        [191, 'Scourge of Winter'], [198, 'The Buried City'], [204, 'The Black Garden'], [218, "Queen's Ransom"],
        [235, 'The Coming War'], [241, "Cayde's Stash"], [250, "Fear's Embrace"], [273, 'Regicide'],
        [387, 'King of the Mountain'], [395, 'The Iron Tomb'],
    ],
};
let pick, until = 0, note = '';

function choose() {
    const open = Object.keys(PLACES).filter(kind => mod.settings[kind]).flatMap(kind => PLACES[kind])
        .filter(place => place !== pick && mod.travel.may(place[0]) === true);
    pick = open[Math.floor(Math.random() * open.length)];
    note = pick ? pick[1] + '?   ' + mod.keyName('pick') + ': go   wait: no' : 'Nothing is open just now';
    until = mod.now() + 6;
}
mod.on('key', ev => {
    if (ev.key !== mod.settings.pick || mod.game.where !== 'world' || mod.game.inMenu || !mod.travel.here()) return;
    if (!ev.down || ev.repeat) return true;
    if (pick && mod.now() < until) {
        note = mod.travel.go(pick[0]) ? 'On the way: ' + pick[1] : 'Not now';
        pick = undefined;
        until = mod.now() + 4;
    } else choose();
    return true;
});
mod.on('draw', () => {
    if (mod.now() >= until) return;
    const { w, h, scale } = mod.draw.size(), size = 26 * scale, wide = mod.draw.width(size, note) + 40 * scale;
    mod.draw.rect((w - wide) / 2, h * 0.3, wide, 50 * scale, 0x000000b0, 8 * scale);
    mod.draw.text((w - wide) / 2 + 20 * scale, h * 0.3 + 11 * scale, size, 0xffe066ff, note);
});
