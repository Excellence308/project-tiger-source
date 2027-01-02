// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// While fire is held it lets go of it for a moment, again and again. A weapon never fires faster than it can.
'use strict';

let on = true, blocked = false, since = 0, note = 0;

function block(to) {
    if (blocked === to) return;
    blocked = to;
    mod.input.block(...(to ? ['fire'] : []));
}
mod.on('key', ev => {
    if (ev.key !== mod.settings.toggle || mod.game.where !== 'world' || mod.game.inMenu) return;
    if (ev.down && !ev.repeat) {
        on = !on;
        note = mod.now() + 2;
    }
    return true;
});
mod.on('draw', () => {
    const t = mod.now();
    if (!on || !mod.input.held('fire')) {
        block(false);
        since = t;
    } else {
        block(((t - since) * mod.settings.rate) % 1 >= 0.5);
    }
    if (t > note) return;
    const { w, h, scale } = mod.draw.size(), text = on ? 'Rapid trigger on' : 'Rapid trigger off', size = 20 * scale;
    mod.draw.text((w - mod.draw.width(size, text)) / 2, h * 0.7, size, 0xffffffff, text);
});
