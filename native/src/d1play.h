// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: what the mods may do to the player's own Guardian, view, buttons and sound (d1play.c).
#pragma once
#include "d1.h"

int d1_play(int ask, float v[8]);  // any thread: one of D1MOD_* (../../mods/runtime/d1mod.h). 0: not now

// Game:Main, each for its one place in the game's own work
void d1_play_tick(void);                    // d1tele.c: once a simulation tick
void d1_play_input(u64 slots);              // d1mouse.c: player 0's buttons, once the game has read them
float d1_play_zoom(void);                   // d1mouse.c: 1 is the game's own view
void d1_play_tilt(u64 camera);              // d1mouse.c: before the game uses the camera it has worked out
int d1_play_hud_off(void);                  // d1camera.c
// the sound thread: a port's finished samples
void d1_play_sound(float* samples, u32 frames, int channels, u32 rate, int port);
