// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the player's own element, and the colour of the ability boxes (d1abilities.c).
#pragma once
#include "d1.h"

void d1_abilities_frame(u64 cui_manager);  // Game:Main, right after the game updated its HUD
const char* d1_abilities_element(void);    // "arc", "solar" or "void"; "" while it isn't known. Any thread
void d1_abilities_colour(int rgb);         // 0xRRGGBB; -1: the game's own. Any thread
int d1_cui_show(u64 widget, int on);       // d1mouse.c, Game:Main: the game's own show or hide; 0: not found in this build
