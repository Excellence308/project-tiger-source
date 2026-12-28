// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: which control of the player's controller presses which button of the DualShock 4 that the game knows. The only
// such table: input.c reads the controller by it, and d1prompts.c finds in it whose picture to show for a button.
#ifndef D1_PAD_MAP_H
#define D1_PAD_MAP_H
#include "d1.h"

// PS4 pad button bits
#define B_L3 0x2
#define B_R3 0x4
#define B_OPTIONS 0x8
#define B_UP 0x10
#define B_RIGHT 0x20
#define B_DOWN 0x40
#define B_LEFT 0x80
#define B_L2 0x100
#define B_R2 0x200
#define B_L1 0x400
#define B_R1 0x800
#define B_TRIANGLE 0x1000
#define B_CIRCLE 0x2000
#define B_CROSS 0x4000
#define B_SQUARE 0x8000
#define B_TOUCHPAD 0x100000
// the sticks have no bit in the game's pad state; these only name them here
#define B_LSTICK 0x1000000
#define B_RSTICK 0x2000000

// SDL's numbers: SDL_GamepadButton, and PAD_AXIS plus a SDL_GamepadAxis. SDL names a button by its place, so SOUTH is A on an
// Xbox controller and the cross on a PlayStation one. (GUIDE, the middle button, is the system's: the game gets nothing for it.)
enum {
    PAD_SOUTH, PAD_EAST, PAD_WEST, PAD_NORTH, PAD_BACK, PAD_GUIDE, PAD_START, PAD_L3, PAD_R3, PAD_L1, PAD_R1,
    PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_TOUCHPAD = 20,
    PAD_AXIS = 32, PAD_LX = PAD_AXIS, PAD_LY, PAD_RX, PAD_RY, PAD_L2, PAD_R2, PAD_CONTROLS
};
static const struct { u8 control; u32 ps; } k_pad_map[] = {
    {PAD_SOUTH, B_CROSS}, {PAD_EAST, B_CIRCLE}, {PAD_WEST, B_SQUARE}, {PAD_NORTH, B_TRIANGLE}, {PAD_BACK, B_TOUCHPAD},
    {PAD_START, B_OPTIONS}, {PAD_L3, B_L3}, {PAD_R3, B_R3}, {PAD_L1, B_L1}, {PAD_R1, B_R1}, {PAD_UP, B_UP}, {PAD_DOWN, B_DOWN},
    {PAD_LEFT, B_LEFT}, {PAD_RIGHT, B_RIGHT}, {PAD_TOUCHPAD, B_TOUCHPAD},
    {PAD_L2, B_L2}, {PAD_R2, B_R2}, {PAD_LX, B_LSTICK}, {PAD_RX, B_RSTICK},
};
enum { PAD_MAPPED = sizeof k_pad_map / sizeof *k_pad_map };
#endif
