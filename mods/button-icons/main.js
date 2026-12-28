// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The buttons of the player's own controller in the game's prompts. The game has the pictures (native/src/d1padart.h).
'use strict';

const show = () => mod.hud.buttonIcons(mod.settings.controller);
mod.on('settings', show);
show();
