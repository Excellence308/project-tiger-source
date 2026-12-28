// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Runs in every mod's context before the mod: builds the global `mod` and hands the runtime
// the one function it calls events through.
(function (host, id) {
    'use strict';
    // no building code from text
    for (const f of [function () {}, async function () {}, function* () {}, async function* () {}])
        Object.defineProperty(Object.getPrototypeOf(f), 'constructor', { value: undefined });
    delete globalThis.eval;
    delete globalThis.Function;

    const events = ['draw', 'key', 'text', 'wheel', 'net', 'connected', 'disconnected', 'settings', 'game'];
    const handlers = new Map(events.map(e => [e, []]));
    const timers = [];

    // One line of editable text: characters are code points, so nothing is ever cut in half.
    function textbox(options) {
        const max = (options && options.max) || 200;
        let chars = [], caret = 0, anchor = 0;
        const clean = s => Array.from(String(s)).filter(c => c >= ' ' && c !== '\x7f');
        const range = () => [Math.min(caret, anchor), Math.max(caret, anchor)];
        const move = (to, select) => {
            caret = Math.max(0, Math.min(chars.length, to));
            if (!select) anchor = caret;
        };
        const erase = () => {
            const [a, b] = range();
            chars.splice(a, b - a);
            move(a);
            return b > a;
        };
        return {
            max,
            get text() { return chars.join(''); },
            get length() { return chars.length; },
            get caret() { return caret; },
            get before() { return chars.slice(0, caret).join(''); },
            get selection() { const [a, b] = range(); return [a, b]; },
            set(s) { chars = clean(s).slice(0, max); move(chars.length); },
            clear() { chars = []; move(0); },
            insert(s) {
                erase();
                const add = clean(s).slice(0, max - chars.length);
                chars.splice(caret, 0, ...add);
                move(caret + add.length);
            },
            // ev is a "key" event; true when the box used it
            key(ev) {
                if (!ev.down) return false;
                const [a, b] = range();
                switch (ev.key) {
                case 'left': move(!ev.shift && b > a ? a : caret - 1, ev.shift); return true;
                case 'right': move(!ev.shift && b > a ? b : caret + 1, ev.shift); return true;
                case 'home': move(0, ev.shift); return true;
                case 'end': move(chars.length, ev.shift); return true;
                case 'backspace':
                    if (!erase() && caret > 0) { chars.splice(caret - 1, 1); move(caret - 1); }
                    return true;
                case 'delete':
                    if (!erase()) chars.splice(caret, 1);
                    return true;
                case 'a':
                    if (!ev.ctrl) return false;
                    anchor = 0;
                    caret = chars.length;
                    return true;
                }
                return false;
            },
        };
    }

    const mod = {
        id,
        settings: {},
        game: { where: 'title', activity: '', player: '', inMenu: false, element: '' },
        now: () => host.now(),
        on(name, fn) {
            if (!handlers.has(name)) throw new Error('unknown event "' + name + '"');
            if (typeof fn !== 'function') throw new Error('mod.on needs a function');
            handlers.get(name).push(fn);
        },
        every(seconds, fn) {
            if (!(seconds > 0) || typeof fn !== 'function') throw new Error('mod.every needs seconds and a function');
            if (timers.length >= 64) throw new Error('too many timers');
            timers.push({ seconds, fn, next: host.now() + seconds });
        },
        draw: {
            rect: (x, y, w, h, rgba, radius) => host.rect(x, y, w, h, rgba, radius || 0),
            text: (x, y, size, rgba, s) => host.text(x, y, size, rgba, String(s)),
            width: (size, s) => host.width(size, String(s)),
            clip: (x, y, w, h) => host.clip(x || 0, y || 0, w || 0, h || 0),
            size: () => host.size(),
        },
        hud: {
            abilityColour(rgb) {
                if (rgb === undefined || rgb === null) return host.abilityColour(-1);
                if (!Number.isInteger(rgb) || rgb < 0 || rgb > 0xffffff) throw new Error('abilityColour needs 0xRRGGBB, or nothing');
                host.abilityColour(rgb);
            },
            buttonIcons: controller => host.buttonIcons(controller === undefined || controller === null ? null : String(controller)),
        },
        player: {
            sprintCooldown(on) {
                if (on !== undefined && typeof on !== 'boolean') throw new Error('sprintCooldown needs true or false');
                host.sprintCooldown(on !== false);
            },
        },
        travel: {
            here: () => host.travel(0, 0),
            may(activity) {
                if (!Number.isInteger(activity)) throw new Error('travel.may needs an activity');
                return host.travel(1, activity);
            },
            go(activity) {
                if (!Number.isInteger(activity)) throw new Error('travel.go needs an activity');
                return host.travel(2, activity);
            },
        },
        keyName(setting) {
            const v = Object.prototype.hasOwnProperty.call(mod.settings, setting) ? mod.settings[setting] : setting;
            return host.keyName(String(v));
        },
        input: { capture: on => host.capture(!!on) },
        net: { send: o => host.send(o) },
        join: (session, invitation) => host.join(String(session), String(invitation)),
        log: (...parts) => host.log(parts.map(String).join(' ')),
        textbox,
    };
    Object.defineProperty(globalThis, 'mod', { value: mod });

    return function emit(name, arg) {
        if (name === 'timers') {
            for (const t of timers) {
                if (arg < t.next) continue;
                t.next = arg + t.seconds;
                t.fn();
            }
            return false;
        }
        if (name === 'settings') mod.settings = arg;
        if (name === 'game') mod.game = arg;
        let used = false;
        for (const fn of handlers.get(name))
            if (fn(arg) === true) used = true;
        return used;
    };
})
