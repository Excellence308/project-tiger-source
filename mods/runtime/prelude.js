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

    // the order of D1MOD_BODY and the buttons in d1mod.h
    const [BODY, HELD, CLOCK, PUSH, PLACE, AMMO, TONE, GRAVITY, ZOOM, TILT, HUD, HOLD, BLOCK, VOLUME] = Array(14).keys();
    const BUTTONS = { aim: 0, fire: 1, sprint: 8, jump: 10, crouch: 11, reload: 12, switch: 13, grenade: 14, melee: 15, forward: 17, back: 18, left: 19, right: 20 };
    const play = (ask, a, b, c) => host.play(ask, a || 0, b || 0, c || 0);
    const bits = names => names.reduce((all, name) => {
        if (!Object.prototype.hasOwnProperty.call(BUTTONS, name)) throw new Error('no such button: ' + name);
        return all | 1 << BUTTONS[name];
    }, 0);
    const UPSCALING = ['off', 'fsr1', 'fsr3', 'fsr4', 'metalfx', 'xess'];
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
            show: on => !!play(HUD, on === false ? 0 : 1),
            buttonIcons: controller => host.buttonIcons(controller === undefined || controller === null ? null : String(controller)),
        },
        player: {
            sprintCooldown(on) {
                if (on !== undefined && typeof on !== 'boolean') throw new Error('sprintCooldown needs true or false');
                host.sprintCooldown(on !== false);
            },
            damage(dealt, taken) {
                const percent = n => Number.isInteger(n) && n >= 10 && n <= 1000;
                if (!percent(dealt) || !percent(taken)) throw new Error('damage needs two percentages from 10 to 1000');
                host.damage(dealt, taken);
            },
            // undefined while there is no Guardian
            body() {
                const v = play(BODY);
                return v && { x: v[0], y: v[1], z: v[2], vx: v[3], vy: v[4], vz: v[5], heading: v[6], speed: Math.hypot(v[3], v[4]) };
            },
            push: (x, y, z) => !!play(PUSH, x, y, z),
            place: (x, y, z) => !!play(PLACE, x, y, z),
            gravity: percent => !!play(GRAVITY, percent === undefined ? 100 : percent),
            ammo: () => !!play(AMMO),
            sparrowWait(on) {
                if (on !== undefined && typeof on !== 'boolean') throw new Error('sparrowWait needs true or false');
                host.sparrowWait(on !== false);
            },
        },
        camera: {
            free: on => host.camera(0, on === false ? 0 : 1, 0, 0),
            fly: (ahead, right, up) => host.camera(1, ahead || 0, right || 0, up || 0),
            zoom: times => !!play(ZOOM, times === undefined ? 1 : times),
            tilt: degrees => !!play(TILT, degrees || 0),
            panorama: () => host.camera(2, 0, 0, 0) === 1,
            behind(distance, up) {
                if (distance === false || distance === undefined || distance === null) return host.camera(3, 0, 0, 0);
                return host.camera(3, 1, distance, up || 0);
            },
        },
        sound: {
            volume: percent => !!play(VOLUME, percent === undefined ? 100 : percent),
            tone: (hertz, ms, percent) => !!play(TONE, hertz, ms, percent === undefined ? 50 : percent),
        },
        clock() {
            const v = play(CLOCK);
            return v && { hour: v[0], minute: v[1], second: v[2] };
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
            director: () => host.travel(3, 0),
            state() {
                const n = host.travel(4, 0);
                return n >= 16 ? n - 16 : [undefined, 'loading', 'director', 'refused', 'failed'][n];
            },
        },
        // how the picture is made: the scene's size, and what brings it to the size of the output
        picture: {
            // undefined where the game can't draw the scene smaller than its output
            state() {
                const output = host.picture(1, 0);
                if (!output) return undefined;
                return { scene: host.picture(0, 0), output, upscaling: UPSCALING[host.picture(2, 0)], upscalings: UPSCALING.filter((_, i) => host.picture(3, i) === 1) };
            },
            upscaling(name) {
                const i = UPSCALING.indexOf(name);
                if (i < 0) throw new Error('no such upscaling: ' + name);
                return host.picture(4, i) === 1;
            },
            // the scene's lines (its width follows); without a number the size the game is set to
            scene(lines) {
                if (lines === undefined || lines === null) return host.picture(5, 0) === 1;
                if (!Number.isInteger(lines) || lines < 360 || lines > 2160) throw new Error('picture.scene needs 360 to 2160 lines');
                return host.picture(5, lines) === 1;
            },
        },
        // one of its own settings, as if the player had changed it in F10; it stays for the next start
        save(key, value) {
            if (!Object.prototype.hasOwnProperty.call(mod.settings, key)) throw new Error('no such setting: ' + key);
            const ok = host.save(key, JSON.stringify(value));
            if (ok) mod.settings = Object.assign({}, mod.settings, { [key]: value });
            return ok;
        },
        keyName(setting) {
            const v = Object.prototype.hasOwnProperty.call(mod.settings, setting) ? mod.settings[setting] : setting;
            return host.keyName(String(v));
        },
        input: {
            capture: on => host.capture(!!on),
            held: name => { const all = bits([name]), v = play(HELD); return !!v && (v[0] & all) !== 0; },
            hold: (...names) => !!play(HOLD, bits(names)),
            block: (...names) => !!play(BLOCK, bits(names)),
        },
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
