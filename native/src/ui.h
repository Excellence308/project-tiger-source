// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the F10 panel and the stats overlay (ui.c)
#pragma once
#include "d1.h"
typedef struct { int x, y, w, h; u64 off; } UiRect;
int d1_ui_open(void);
int d1_ui_has_notice(void);
void d1_ui_toggle(void);
void d1_ui_mouse_move(float x, float y);  // window pixels
void d1_ui_mouse_button(int b, int down); // 0 left, 1 right, 2 middle
void d1_ui_wheel(float dy);
void d1_ui_key(u16 scancode);             // a key press while the panel is open
int d1_ui_take_fullscreen_request(void);
int d1_ui_exit_requested(void);
void d1_ui_note_fullscreen(int on);
void d1_ui_frame_presented(u64 ns, const PresentSample* sample);
void d1_ui_font_preload(void);
int d1_ui_draw(u8* buf, u64 cap, int win_w, int win_h, int bgra, UiRect* out, int max);
// d1mouse.c
void d1_mouse_install(void);
void d1_mouse_add(float dx, float dy);
int d1_mouse_menu(void);
int d1_fov_available(void);
// d1rate.c
void d1_rate_set(int fps);
int d1_rate_current(void);
void d1_rate_stats(float* ticks, float* speed);
float d1_ui_teleport_distance(void);
void d1_ui_teleport_status(const char* s);
void d1_ui_items_status(const char* s);
int d1_ui_take_url(char* out, int n);
// d1tele.c
int d1_player_pos(float pos[3]);
void d1_teleport(float metres, char* status, int n);
int d1_ui_invite_key(int key, int down); // 'y' / 'n' while a fireteam invitation shows; 1 when taken
void d1_ui_invite_poll(void);
