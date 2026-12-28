// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the F10 panel and the stats overlay (ui.c)
#pragma once
#include "d1.h"
typedef struct { int x, y, w, h; u64 off; } UiRect;
int d1_ui_open(void);
int d1_ui_capturing_hotkey(void);          // the panel waits for a shortcut's new key: it gets the next press
void d1_ui_toggle(void);
void d1_ui_mouse_move(float x, float y);  // window pixels
void d1_ui_mouse_button(int b, int down); // 0 left, 1 right, 2 middle, 3 mouse 4, 4 mouse 5
void d1_ui_wheel(float dy);
void d1_ui_key(u16 scancode);             // a key press while the panel is open
int d1_ui_take_fullscreen_request(void);
int d1_ui_exit_requested(void);
void d1_ui_note_fullscreen(int on);
void d1_ui_frame_presented(void);
int d1_ui_showing(void);
int d1_ui_draw(u8* buf, u64 cap, int win_w, int win_h, int bgra, UiRect* out, int max);
void d1_ui_text(const char* utf8);         // typed text while the panel is open
int d1_ui_typing(void);                    // one of the panel's text boxes has the keyboard
// What the mods draw (d1mods.c). The drawing thread fills the list between mod_begin and
// mod_bounds, then paints the pixels it covers as premultiplied RGBA bytes.
void d1_ui_mod_begin(void);
void d1_ui_mod_rect(float x, float y, float w, float h, u32 rgba, float radius);
void d1_ui_mod_text(float x, float y, float size, u32 rgba, const char* utf8); // size: line height
void d1_ui_mod_clip(float x, float y, float w, float h);                       // w <= 0: none
float d1_ui_mod_text_width(float size, const char* utf8);                      // any thread
int d1_ui_mod_bounds(int win_w, int win_h, UiRect* box);                       // 0: nothing to draw
void d1_ui_mod_paint(u32* px, const UiRect* box);
// d1mouse.c
typedef enum {
    D1_UI_MODE_NONE   = 0,  // gameplay / no blocking UI
    D1_UI_MODE_CURSOR = 1,  // active input screen has a menu cursor
    D1_UI_MODE_MODAL  = 2,  // cursor-less modal overlay (Enter = confirm, Esc = cancel)
    D1_UI_MODE_PROMPT = 3,  // standalone full-screen prompt (e.g. splash screen: LMB/Enter/Space = confirm)
} D1MouseUiMode;
void d1_mouse_install(void);
void d1_mouse_add(float dx, float dy);
D1MouseUiMode d1_mouse_ui_mode(void);
int d1_mouse_menu(void);
int d1_fov_available(void);
void d1_mouse_cursor_norm(float* nx, float* ny);
void d1_mouse_sync_cursor_norm(float nx, float ny);
void d1_mouse_modal_set_cursor(float nx, float ny);
void d1_mouse_modal_clear_cursor(void);
int d1_mouse_modal_cursor(float* nx, float* ny);
u32 d1_mouse_modal_hit_button(void);
int d1_mouse_modal_hover_rect(float* x0, float* y0, float* x1, float* y1, float* fade_out, u64* key_out);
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
int d1_teleport_on(void);   // D1_TELEPORT=1
void d1_teleport(float metres, char* status, int n);
int d1_ui_invite_key(int key, int down); // 'y' / 'n' while a fireteam invitation shows; 1 when taken
void d1_ui_invite_poll(void);
float d1_ui_label_width(const char* s, float em);  // the panel's font, for the keys in the game's prompts
void d1_ui_label_draw(const char* s, float em, float x, float y, u8* mask, int w, int h);
