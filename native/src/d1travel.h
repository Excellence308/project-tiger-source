// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: from a social space straight to a destination (d1travel.c).
#pragma once
#include "d1.h"

void d1_travel_frame(void);        // Game:Main, once a frame
// Any thread. The game is only looked at while somebody keeps asking the first of these.
int d1_travel_here(void);          // 1: in a social space (the Tower ...), and it is the player who takes the fireteam somewhere
int d1_travel_may(int activity);   // whether the game would let them in: 1 yes, 0 no, -1 not known yet (ask again)
int d1_travel_go(int activity);    // 1: asked for; the log says what came of it
