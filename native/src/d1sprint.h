// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the cooldown of the player's own sprint, for the mods (d1sprint.c).
#pragma once
#include "d1.h"

void d1_sprint_frame(void);           // Game:Main, once a frame
void d1_sprint_cooldown(int on);      // any thread. 0: the player's own sprint has none, 1: the game's own rule
