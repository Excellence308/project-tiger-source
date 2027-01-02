// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Runs in the runtime's own context, never in a mod's: checks mod.json, reads and writes
// mods.json, and addresses what a mod sends. Every refusal is one plain sentence.
(function (isKey) {
    'use strict';
    const object = v => v !== null && typeof v === 'object' && !Array.isArray(v);
    const fail = why => { throw new Error(why); };
    const read = text => { try { return JSON.parse(text); } catch (e) { return undefined; } };

    function valid(def, v) {
        switch (def.type) {
        case 'bool': return typeof v === 'boolean';
        case 'choice': return def.options.includes(v);
        case 'number': return Number.isFinite(v) && v >= def.min && v <= def.max;
        case 'key': return typeof v === 'string' && v !== 'escape' && v !== 'f10' && isKey(v);
        case 'text': return typeof v === 'string' && v.length <= 256;
        }
        return false;
    }

    function manifest(text, folder, server) {
        const m = read(text);
        if (!object(m)) fail('Its mod.json is not valid JSON.');
        for (const [field, max] of [['id', 32], ['name', 63], ['version', 23], ['author', 63],
                                    ['description', 255], ['licence', 63], ['main', 120]]) {
            if (typeof m[field] !== 'string' || !m[field] || m[field].length > max)
                fail('Its mod.json needs "' + field + '" (text, at most ' + max + ' characters).');
        }
        if (!/^[a-z0-9-]{2,32}$/.test(m.id)) fail('Its id may only use a-z, 0-9 and "-" (2 to 32 characters).');
        if (m.id !== folder) fail('Its id must be the same as its folder name.');
        if (m.game !== '56578') fail('It was made for another game version.');
        if (m.api !== 1) fail('It needs another version of the mod system.');
        if (!m.main.split('/').every(p => /^[A-Za-z0-9_-][A-Za-z0-9._-]*$/.test(p)))
            fail('Its "main" points outside its folder.');
        if (!Array.isArray(m.servers) || !m.servers.length ||
            !m.servers.every(s => s === 'our' || s === 'this-pc'))
            fail('Its "servers" must list "our" or "this-pc".');
        if (m.group !== undefined && (typeof m.group !== 'string' || m.group.length > 31)) fail('Its "group" must be text, at most 31 characters.');
        const settings = m.settings === undefined ? [] : m.settings;
        if (!Array.isArray(settings) || settings.length > 32) fail('Its "settings" must be a list of at most 32.');
        const seen = new Set();
        for (const s of settings) {
            if (!object(s) || typeof s.key !== 'string' || !/^[a-z0-9_-]{1,32}$/.test(s.key) || seen.has(s.key))
                fail('One of its settings has a missing or repeated "key".');
            seen.add(s.key);
            const bad = () => fail('Its setting "' + s.key + '" is not complete or not valid.');
            if (typeof s.label !== 'string' || !s.label) bad();
            if (s.type === 'choice' && !(Array.isArray(s.options) && s.options.length && s.options.length <= 8 &&
                                         s.options.every(o => typeof o === 'string' && o.length < 32))) bad();
            if (s.type === 'number' && !(Number.isFinite(s.min) && Number.isFinite(s.max) &&
                                         Number.isFinite(s.step) && s.step > 0 && s.min <= s.max)) bad();
            if (!valid(s, s.default)) bad();
        }
        return JSON.stringify({ name: m.name, version: m.version, author: m.author, description: m.description, group: m.group || '',
                                main: m.main, here: server === 'this-pc' || m.servers.includes(server), settings: JSON.stringify(settings) });
    }

    function state(text) {
        const s = text === '' ? {} : read(text);
        if (!object(s)) return undefined;
        if (!object(s.on)) s.on = {};
        if (!object(s.settings)) s.settings = {};
        return s;
    }
    const own = (o, k) => Object.prototype.hasOwnProperty.call(o, k) ? o[k] : undefined;

    return {
        manifest,
        readable: text => state(text) !== undefined,
        on: (text, id) => { const s = state(text); return !!s && own(s.on, id) === true; },
        // the mod's settings: what the player chose where it is valid, else the default
        settings: (text, id, defs) => {
            const s = state(text);
            const chosen = s && object(own(s.settings, id)) ? s.settings[id] : {};
            const out = {};
            for (const def of JSON.parse(defs)) {
                const v = own(chosen, def.key);
                out[def.key] = valid(def, v) ? v : def.default;
            }
            return JSON.stringify(out);
        },
        write: (text, id, on) => {
            const s = state(text) || { on: {}, settings: {} };
            s.v = 1;
            s.on[id] = on === '1';
            return JSON.stringify(s);
        },
        route: json => { const o = JSON.parse(json); if (!object(o)) fail('not an object'); return typeof o.mod === 'string' ? o.mod : ''; },
        // one setting a line: fields apart by \x1f, a choice's options by \x1d
        describe: (values, defs) => {
            const v = JSON.parse(values);
            return JSON.parse(defs).map(d => [d.key, d.type, d.label, String(v[d.key]), d.min || 0, d.max || 0,
                                              d.step || 0, (d.options || []).join('\x1d')]
                                             .map(f => String(f).replace(/[\x1e\x1f]/g, ' ')).join('\x1f')).join('\x1e');
        },
        // mods.json with that setting chosen; refused when it isn't one the mod describes
        choose: (text, id, key, json, defs) => {
            const def = JSON.parse(defs).find(d => d.key === key);
            const value = read(json);
            if (!def || !valid(def, value)) fail('not a value of this setting');
            const s = state(text) || { on: {}, settings: {} };
            s.v = 1;
            if (!object(own(s.settings, id))) s.settings[id] = {};
            s.settings[id][key] = value;
            return JSON.stringify(s);
        },
        // the keys a mod sees without holding the keyboard: what its key settings name
        opens: (values, defs) => {
            const v = JSON.parse(values);
            const keys = JSON.parse(defs).filter(d => d.type === 'key').map(d => v[d.key]);
            if (keys.includes('enter')) keys.push('numpad_enter');
            return '|' + keys.join('|') + '|';
        },
        // a join the server sends: "session\x1finvitation", or nothing
        invite: json => {
            const o = JSON.parse(json);
            const fits = (v, max) => typeof v === 'string' && v.length > 0 && v.length <= max &&
                !/[\x00-\x1f]/.test(v);
            return object(o) && o.op === 'join' && fits(o.session, 45) && fits(o.invitation, 60)
                ? o.session + '\x1f' + o.invitation : '';
        },
        address: (json, id) => {
            const o = JSON.parse(json);
            if (!object(o)) fail('mod.net.send needs an object');
            delete o.mod;
            return JSON.stringify(Object.assign({ mod: id }, o));
        },
    };
})
