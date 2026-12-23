// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: procedural Destiny-2-style PC keyboard & mouse keycap glyphs for destiny_symbols_ps4.ttf.
//
// Destiny 1 extracts destiny_symbols_ps4.ttf into temp/fonts/ and opens it through FreeType.
// Weapon, subclass, and element icons (U+E100..U+E153, U+E052) live in the same font alongside
// the PS4 controller button icons (U+E000..U+E026). This module preserves ALL original PS4 and
// icon glyphs untouched, appends a complete 89-glyph pre-baked physical PC keycap / mouse-button
// vector atlas at U+E200..U+E259 (styled with Destiny's own Neue Haas Grotesk Bold when present),
// and caches the synthesized destiny_symbols_pc.ttf in <user dir> so the game directory stays
// strictly read-only and zero copyrighted font assets are bundled.
#define _GNU_SOURCE
#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "d1.h"
#include "settings.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#pragma GCC diagnostic pop

// ---- Big-endian helpers ----
static u16 rd16(const u8* p) { return (u16)(((u16)p[0] << 8) | p[1]); }
static s16 rds16(const u8* p) { return (s16)rd16(p); }
static u32 rd32(const u8* p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}
static void wr16(u8* p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void wrs16(u8* p, s16 v) { wr16(p, (u16)v); }
static void wr32(u8* p, u32 v) {
    p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}

static u32 ttf_checksum(const u8* data, u32 len) {
    u32 sum = 0;
    u32 n = (len + 3u) / 4u;
    for (u32 i = 0; i < n; i++) {
        u32 off = i * 4u;
        u32 w = 0;
        for (u32 b = 0; b < 4u; b++) {
            w <<= 8;
            if (off + b < len) w |= data[off + b];
        }
        sum += w;
    }
    return sum;
}

// ---- Simple TrueType glyph outline builder (1000 UPM, Y-up, CW = solid, CCW = hole) ----
#define MAX_GLYPH_PTS 2048
#define MAX_GLYPH_CONTOURS 64

typedef struct {
    s16 x, y;
    u8 on; // bit 0 = on-curve
} GlyphPt;

typedef struct {
    GlyphPt pts[MAX_GLYPH_PTS];
    u16 ends[MAX_GLYPH_CONTOURS];
    int npts;
    int ncontours;
} GlyphBuild;

static void gb_init(GlyphBuild* g) { g->npts = 0; g->ncontours = 0; }

static void gb_pt(GlyphBuild* g, float fx, float fy, u8 on) {
    if (g->npts >= MAX_GLYPH_PTS) return;
    s16 x = (s16)lrintf(fx);
    s16 y = (s16)lrintf(fy);
    g->pts[g->npts++] = (GlyphPt){x, y, on ? 1 : 0};
}

static void gb_end_contour_rev(GlyphBuild* g, int reverse) {
    if (g->ncontours >= MAX_GLYPH_CONTOURS || g->npts == 0) return;
    int start = g->ncontours ? (g->ends[g->ncontours - 1] + 1) : 0;
    if (g->npts <= start) return;
    // Drop trailing duplicate of first point if present.
    if (g->npts > start + 1 &&
        g->pts[g->npts - 1].x == g->pts[start].x &&
        g->pts[g->npts - 1].y == g->pts[start].y &&
        g->pts[g->npts - 1].on && g->pts[start].on) {
        g->npts--;
    }
    if (g->npts <= start) return;
    if (reverse) {
        int lo = start, hi = g->npts - 1;
        while (lo < hi) {
            GlyphPt tmp = g->pts[lo];
            g->pts[lo] = g->pts[hi];
            g->pts[hi] = tmp;
            lo++; hi--;
        }
    }
    g->ends[g->ncontours++] = (u16)(g->npts - 1);
}

static void gb_end_contour(GlyphBuild* g) { gb_end_contour_rev(g, 0); }

// Rounded rectangle with independent per-corner radii (tl, tr, br, bl).
// ccw = 0 -> clockwise (solid), ccw = 1 -> counter-clockwise (cutout/hole).
static void gb_rounded_rect4(GlyphBuild* g, float x0, float y0, float x1, float y1,
                             float rtl, float rtr, float rbr, float rbl, int ccw) {
    float maxr = fminf((x1 - x0) * 0.5f, (y1 - y0) * 0.5f);
    if (rtl > maxr) rtl = maxr;
    if (rtr > maxr) rtr = maxr;
    if (rbr > maxr) rbr = maxr;
    if (rbl > maxr) rbl = maxr;
    if (!ccw) {
        // Clockwise (Y-up): top-left -> top-right -> bottom-right -> bottom-left
        gb_pt(g, x0 + rtl, y1, 1);
        gb_pt(g, x1 - rtr, y1, 1);
        if (rtr > 1.0f) { gb_pt(g, x1, y1, 0); gb_pt(g, x1, y1 - rtr, 1); }
        gb_pt(g, x1, y0 + rbr, 1);
        if (rbr > 1.0f) { gb_pt(g, x1, y0, 0); gb_pt(g, x1 - rbr, y0, 1); }
        gb_pt(g, x0 + rbl, y0, 1);
        if (rbl > 1.0f) { gb_pt(g, x0, y0, 0); gb_pt(g, x0, y0 + rbl, 1); }
        gb_pt(g, x0, y1 - rtl, 1);
        if (rtl > 1.0f) { gb_pt(g, x0, y1, 0); }
    } else {
        // Counter-clockwise (Y-up): top-left -> bottom-left -> bottom-right -> top-right
        gb_pt(g, x0, y1 - rtl, 1);
        gb_pt(g, x0, y0 + rbl, 1);
        if (rbl > 1.0f) { gb_pt(g, x0, y0, 0); gb_pt(g, x0 + rbl, y0, 1); }
        gb_pt(g, x1 - rbr, y0, 1);
        if (rbr > 1.0f) { gb_pt(g, x1, y0, 0); gb_pt(g, x1, y0 + rbr, 1); }
        gb_pt(g, x1, y1 - rtr, 1);
        if (rtr > 1.0f) { gb_pt(g, x1, y1, 0); gb_pt(g, x1 - rtr, y1, 1); }
        gb_pt(g, x0 + rtl, y1, 1);
        if (rtl > 1.0f) { gb_pt(g, x0, y1, 0); }
    }
    gb_end_contour(g);
}

static void gb_rounded_rect(GlyphBuild* g, float x0, float y0, float x1, float y1, float r, int ccw) {
    gb_rounded_rect4(g, x0, y0, x1, y1, r, r, r, r, ccw);
}

static void gb_keycap_frame(GlyphBuild* g, float x0, float y0, float x1, float y1, float r, float border) {
    gb_rounded_rect(g, x0, y0, x1, y1, r, 0);
    float ir = r > border ? (r - border * 0.7f) : 18.0f;
    gb_rounded_rect(g, x0 + border, y0 + border, x1 - border, y1 - border, ir, 1);
}

// ---- Sans-serif font loader for keycap letter outlines (TTF + CFF OTF) ----
typedef struct {
    u8* buf;
    stbtt_fontinfo info;
    int ok;
    int is_cff;      // 1 for 'OTTO' CFF OTF (CCW-solid winding -> reverse contours for TrueType)
    float cap_units; // height of 'H' in source font units
    float cap_y0;    // baseline/bottom of 'H'
} LabelFont;

static int load_font_file(const char* path, LabelFont* lf) {
    if (!path || !*path) return 0;
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long sz = ftell(f);
    if (sz < 256 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
    rewind(f);
    u8* buf = malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return 0; }
    fclose(f);
    u32 tag = rd32(buf);
    int is_cff = (tag == 0x4F54544Fu); // 'OTTO'
    if (!is_cff && tag != 0x00010000u && tag != 0x74727565u) { free(buf); return 0; }
    int off = stbtt_GetFontOffsetForIndex(buf, 0);
    if (off < 0 || !stbtt_InitFont(&lf->info, buf, off)) { free(buf); return 0; }
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!stbtt_GetCodepointBox(&lf->info, 'H', &x0, &y0, &x1, &y1) || y1 <= y0) {
        free(buf);
        return 0;
    }
    lf->buf = buf;
    lf->is_cff = is_cff;
    lf->cap_y0 = (float)y0;
    lf->cap_units = (float)(y1 - y0);
    lf->ok = 1;
    return 1;
}

static void load_label_font(LabelFont* lf, const char* font_dir) {
    memset(lf, 0, sizeof *lf);
    // Prefer Destiny's own Neue Haas Grotesk Bold right alongside destiny_symbols_ps4.ttf.
    if (font_dir && *font_dir) {
        char d1_bold[4200], d1_med[4200];
        snprintf(d1_bold, sizeof d1_bold, "%s/nhaasgroteskdspro-75bd.otf", font_dir);
        if (load_font_file(d1_bold, lf)) return;
        snprintf(d1_med, sizeof d1_med, "%s/nhaasgrotesktxpro-65md.otf", font_dir);
        if (load_font_file(d1_med, lf)) return;
    }
#ifdef _WIN32
    const char* win = getenv("WINDIR");
    if (!win || !*win) win = "C:/Windows";
    char segb[512], seg[512], arlb[512], arl[512];
    snprintf(segb, sizeof segb, "%s/Fonts/segoeuib.ttf", win);
    snprintf(seg, sizeof seg, "%s/Fonts/segoeui.ttf", win);
    snprintf(arlb, sizeof arlb, "%s/Fonts/arialbd.ttf", win);
    snprintf(arl, sizeof arl, "%s/Fonts/arial.ttf", win);
    const char* candidates[] = {segb, seg, arlb, arl, NULL};
#else
    char fc_path[512] = "";
    FILE* p = popen("fc-match -f '%{file}' 'sans-serif:bold' 2>/dev/null", "r");
    if (p) {
        if (fgets(fc_path, sizeof fc_path, p))
            fc_path[strcspn(fc_path, "\r\n")] = 0;
        pclose(p);
    }
    const char* candidates[] = {
        fc_path,
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf",
        "/usr/share/fonts/google-noto/NotoSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf",
        NULL,
    };
#endif
    for (int i = 0; candidates[i]; i++) {
        if (load_font_file(candidates[i], lf)) return;
    }
}

static void free_label_font(LabelFont* lf) {
    free(lf->buf);
    memset(lf, 0, sizeof *lf);
}

// Convert a cubic Bezier (p0, c1, c2, p3) to two quadratic Beziers via midpoint subdivision.
static void gb_add_cubic_as_quads(GlyphBuild* g, float x0, float y0, float cx1, float cy1,
                                  float cx2, float cy2, float x3, float y3) {
    float m01x = (x0 + cx1) * 0.5f, m01y = (y0 + cy1) * 0.5f;
    float m12x = (cx1 + cx2) * 0.5f, m12y = (cy1 + cy2) * 0.5f;
    float m23x = (cx2 + x3) * 0.5f, m23y = (cy2 + y3) * 0.5f;
    float q0x = (m01x + m12x) * 0.5f, q0y = (m01y + m12y) * 0.5f;
    float q1x = (m12x + m23x) * 0.5f, q1y = (m12y + m23y) * 0.5f;
    float midx = (q0x + q1x) * 0.5f, midy = (q0y + q1y) * 0.5f;
    float cax = (3.0f * (m01x + q0x) - (x0 + midx)) * 0.25f;
    float cay = (3.0f * (m01y + q0y) - (y0 + midy)) * 0.25f;
    float cbx = (3.0f * (q1x + m23x) - (midx + x3)) * 0.25f;
    float cby = (3.0f * (q1y + m23y) - (midy + y3)) * 0.25f;
    gb_pt(g, cax, cay, 0);
    gb_pt(g, midx, midy, 1);
    gb_pt(g, cbx, cby, 0);
    gb_pt(g, x3, y3, 1);
}

// Crisp fallback stroke bar used only when no system or Destiny label font is available.
static void gb_add_bar(GlyphBuild* g, float x0, float y0, float x1, float y1, float hw) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = hypotf(dx, dy);
    if (len < 1.0f) return;
    float nx = -dy / len * hw, ny = dx / len * hw;
    // Clockwise quad in Y-up coordinates
    gb_pt(g, x0 - nx, y0 - ny, 1);
    gb_pt(g, x0 + nx, y0 + ny, 1);
    gb_pt(g, x1 + nx, y1 + ny, 1);
    gb_pt(g, x1 - nx, y1 - ny, 1);
    gb_end_contour(g);
}

static void gb_add_fallback_text(GlyphBuild* g, const char* text, float x0, float y0, float x1, float y1, float cap_h) {
    size_t len = strlen(text);
    if (!len) return;
    float cw = cap_h * 0.56f, gap = cap_h * 0.20f;
    float tot = len * cw + (len - 1) * gap;
    float avail = (x1 - x0) - 160.0f;
    float s = (tot > avail && avail > 40.0f) ? (avail / tot) : 1.0f;
    cw *= s; gap *= s; float ch = cap_h * s;
    float hw = fmaxf(22.0f, ch * 0.095f);
    float sx = (x0 + x1) * 0.5f - (len * cw + (len - 1) * gap) * 0.5f;
    float by = (y0 + y1) * 0.5f - ch * 0.5f;
    for (size_t i = 0; i < len; i++) {
        float lx = sx + i * (cw + gap), rx = lx + cw, mx = (lx + rx) * 0.5f;
        float ty = by + ch, my = by + ch * 0.5f;
        char c = (char)toupper((unsigned char)text[i]);
        switch (c) {
        case 'E': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, ty, rx, ty, hw); gb_add_bar(g, lx, my, rx * 0.9f + lx * 0.1f, my, hw); gb_add_bar(g, lx, by, rx, by, hw); break;
        case 'F': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, ty, rx, ty, hw); gb_add_bar(g, lx, my, rx * 0.9f + lx * 0.1f, my, hw); break;
        case 'I': gb_add_bar(g, mx, by, mx, ty, hw); break;
        case 'L': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, by, rx, by, hw); break;
        case 'T': gb_add_bar(g, lx, ty, rx, ty, hw); gb_add_bar(g, mx, by, mx, ty, hw); break;
        case 'N': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, ty, rx, by, hw); gb_add_bar(g, rx, by, rx, ty, hw); break;
        case 'H': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, rx, by, rx, ty, hw); gb_add_bar(g, lx, my, rx, my, hw); break;
        case 'V': gb_add_bar(g, lx, ty, mx, by, hw); gb_add_bar(g, rx, ty, mx, by, hw); break;
        case 'A': gb_add_bar(g, lx, by, mx, ty, hw); gb_add_bar(g, rx, by, mx, ty, hw); gb_add_bar(g, lx + cw * 0.2f, my * 0.9f + by * 0.1f, rx - cw * 0.2f, my * 0.9f + by * 0.1f, hw); break;
        case 'C': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, ty, rx, ty, hw); gb_add_bar(g, lx, by, rx, by, hw); break;
        case 'S': gb_add_bar(g, lx, ty, rx, ty, hw); gb_add_bar(g, lx, my, lx, ty, hw); gb_add_bar(g, lx, my, rx, my, hw); gb_add_bar(g, rx, by, rx, my, hw); gb_add_bar(g, lx, by, rx, by, hw); break;
        case 'R': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, ty, rx, ty, hw); gb_add_bar(g, rx, my, rx, ty, hw); gb_add_bar(g, lx, my, rx, my, hw); gb_add_bar(g, mx, my, rx, by, hw); break;
        case 'B': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, ty, rx, ty, hw); gb_add_bar(g, rx, by, rx, ty, hw); gb_add_bar(g, lx, my, rx, my, hw); gb_add_bar(g, lx, by, rx, by, hw); break;
        case 'D': gb_add_bar(g, lx, by, lx, ty, hw); gb_add_bar(g, lx, ty, rx, ty - ch * 0.15f, hw); gb_add_bar(g, rx, by + ch * 0.15f, rx, ty - ch * 0.15f, hw); gb_add_bar(g, lx, by, rx, by + ch * 0.15f, hw); break;
        case 'W': gb_add_bar(g, lx, ty, lx + cw * 0.25f, by, hw); gb_add_bar(g, lx + cw * 0.25f, by, mx, my, hw); gb_add_bar(g, mx, my, rx - cw * 0.25f, by, hw); gb_add_bar(g, rx - cw * 0.25f, by, rx, ty, hw); break;
        case '1': gb_add_bar(g, mx, by, mx, ty, hw); gb_add_bar(g, lx + cw * 0.15f, ty - ch * 0.2f, mx, ty, hw); break;
        default: gb_rounded_rect(g, lx, by, rx, ty, cw * 0.2f, 0); break;
        }
    }
}

// Appends centered TrueType contours for `text` inside box [x0..x1, y0..y1] using `lf`.
static void gb_add_text(GlyphBuild* g, const LabelFont* lf, const char* text,
                        float x0, float y0, float x1, float y1, float target_cap_h) {
    if (!text || !*text) return;
    if (!lf->ok) {
        gb_add_fallback_text(g, text, x0, y0, x1, y1, target_cap_h);
        return;
    }
    size_t len = strlen(text);
    if (len == 0 || len > 12) return;

    float base_scale = target_cap_h / lf->cap_units;
    float total_w = 0.0f;
    float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f;
    float pen = 0.0f;
    float track = (len > 1) ? 16.0f : 0.0f;

    for (size_t i = 0; i < len; i++) {
        int cp = (unsigned char)text[i];
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&lf->info, cp, &adv, &lsb);
        int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
        if (stbtt_GetCodepointBox(&lf->info, cp, &bx0, &by0, &bx1, &by1)) {
            float lx0 = pen + bx0 * base_scale;
            float lx1 = pen + bx1 * base_scale;
            float ly0 = by0 * base_scale;
            float ly1 = by1 * base_scale;
            if (lx0 < min_x) min_x = lx0;
            if (lx1 > max_x) max_x = lx1;
            if (ly0 < min_y) min_y = ly0;
            if (ly1 > max_y) max_y = ly1;
        }
        pen += adv * base_scale;
        if (i + 1 < len) {
            int kern = stbtt_GetCodepointKernAdvance(&lf->info, cp, (unsigned char)text[i + 1]);
            pen += kern * base_scale + track;
        }
    }
    if (max_x <= min_x || max_y <= min_y) return;
    total_w = max_x - min_x;
    float avail_w = (x1 - x0) - 135.0f;
    float fit = (total_w > avail_w && avail_w > 50.0f) ? (avail_w / total_w) : 1.0f;
    float scale = base_scale * fit;
    float scaled_w = total_w * fit;
    float scaled_h = (max_y - min_y) * fit;

    float ox = (x0 + x1) * 0.5f - (min_x * fit + scaled_w * 0.5f);
    float oy = (y0 + y1) * 0.5f - (min_y * fit + scaled_h * 0.5f);

    float cur_x = 0.0f;
    for (size_t i = 0; i < len; i++) {
        int cp = (unsigned char)text[i];
        stbtt_vertex* verts = NULL;
        int nv = stbtt_GetCodepointShape(&lf->info, cp, &verts);
        if (nv > 0 && verts) {
            int in_contour = 0;
            float px = 0.0f, py = 0.0f;
            for (int v = 0; v < nv; v++) {
                float vx = ox + cur_x + verts[v].x * scale;
                float vy = oy + verts[v].y * scale;
                if (verts[v].type == STBTT_vmove) {
                    if (in_contour) gb_end_contour_rev(g, lf->is_cff);
                    gb_pt(g, vx, vy, 1);
                    in_contour = 1;
                } else if (verts[v].type == STBTT_vline) {
                    gb_pt(g, vx, vy, 1);
                } else if (verts[v].type == STBTT_vcurve) {
                    float cx = ox + cur_x + verts[v].cx * scale;
                    float cy = oy + verts[v].cy * scale;
                    gb_pt(g, cx, cy, 0);
                    gb_pt(g, vx, vy, 1);
                } else if (verts[v].type == STBTT_vcubic) {
                    float cx1 = ox + cur_x + verts[v].cx * scale;
                    float cy1 = oy + verts[v].cy * scale;
                    float cx2 = ox + cur_x + verts[v].cx1 * scale;
                    float cy2 = oy + verts[v].cy1 * scale;
                    gb_add_cubic_as_quads(g, px, py, cx1, cy1, cx2, cy2, vx, vy);
                }
                px = vx; py = vy;
            }
            if (in_contour) gb_end_contour_rev(g, lf->is_cff);
            stbtt_FreeShape(&lf->info, verts);
        }
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&lf->info, cp, &adv, &lsb);
        cur_x += adv * scale;
        if (i + 1 < len) {
            int kern = stbtt_GetCodepointKernAdvance(&lf->info, cp, (unsigned char)text[i + 1]);
            cur_x += kern * scale + track * fit;
        }
    }
}

// ---- Destiny-2-style keycap, return arrow, D-pad arrow, and mouse icon builders ----
// Match original destiny_symbols_ps4.ttf full 1000-UPM height (y=-130..875) and bold 72-UPM
// outline so keycaps align with surrounding text and stay crisp/bright at 1080p splash/HUD sizes.
static const float k_cap_y0 = -130.0f;
static const float k_cap_y1 = 875.0f;
static const float k_cap_r = 165.0f;
static const float k_cap_border = 72.0f;

static void build_keycap(GlyphBuild* g, const LabelFont* lf, const char* label, u16* adv_out, s16* lsb_out) {
    gb_init(g);
    size_t len = label ? strlen(label) : 0;
    float x0 = 60.0f;
    float w, cap_h;
    if (len <= 1) {
        w = 1010.0f; cap_h = 560.0f;
    } else if (len <= 3) {
        // Destiny 2 keeps 2-3 char keys like "Esc" and "Tab" in the same clean square keycap.
        w = 1010.0f; cap_h = 445.0f;
    } else if (len == 4) {
        w = 1260.0f; cap_h = 420.0f;
    } else {
        w = 1420.0f; cap_h = 400.0f;
    }
    float x1 = x0 + w;
    gb_keycap_frame(g, x0, k_cap_y0, x1, k_cap_y1, k_cap_r, k_cap_border);
    gb_add_text(g, lf, label, x0 + k_cap_border, k_cap_y0 + k_cap_border,
                x1 - k_cap_border, k_cap_y1 - k_cap_border, cap_h);
    *adv_out = (u16)lrintf(x1 + 60.0f);
    *lsb_out = (s16)lrintf(x0);
}

// Destiny 2 Enter keycap: square rounded outline containing the crisp return arrow symbol.
static void build_enter_keycap(GlyphBuild* g, u16* adv_out, s16* lsb_out) {
    gb_init(g);
    float x0 = 60.0f, x1 = 1070.0f;
    gb_keycap_frame(g, x0, k_cap_y0, x1, k_cap_y1, k_cap_r, k_cap_border);
    // Single non-overlapping clockwise return-arrow polygon centered inside the keycap.
    gb_pt(g, 265.0f, 320.0f, 1); // left arrowhead tip
    gb_pt(g, 470.0f, 465.0f, 1); // arrowhead top corner
    gb_pt(g, 470.0f, 360.0f, 1); // shaft top-left
    gb_pt(g, 760.0f, 360.0f, 1); // inner elbow
    gb_pt(g, 760.0f, 565.0f, 1); // vertical stem top-left
    gb_pt(g, 840.0f, 565.0f, 1); // vertical stem top-right
    gb_pt(g, 840.0f, 280.0f, 1); // outer bottom-right corner
    gb_pt(g, 470.0f, 280.0f, 1); // shaft bottom-left
    gb_pt(g, 470.0f, 175.0f, 1); // arrowhead bottom corner
    gb_end_contour(g);
    *adv_out = 1130;
    *lsb_out = 60;
}

// dir: 0 = Up, 1 = Right, 2 = Down, 3 = Left
static void build_arrow_keycap(GlyphBuild* g, int dir, u16* adv_out, s16* lsb_out) {
    gb_init(g);
    float x0 = 60.0f, x1 = 1070.0f;
    gb_keycap_frame(g, x0, k_cap_y0, x1, k_cap_y1, k_cap_r, k_cap_border);
    float cx = (x0 + x1) * 0.5f;
    float cy = (k_cap_y0 + k_cap_y1) * 0.5f;
    float r = 230.0f;
    // Clockwise solid triangle
    if (dir == 0) { // Up
        gb_pt(g, cx, cy + r, 1);
        gb_pt(g, cx + r, cy - r * 0.72f, 1);
        gb_pt(g, cx - r, cy - r * 0.72f, 1);
    } else if (dir == 1) { // Right
        gb_pt(g, cx + r, cy, 1);
        gb_pt(g, cx - r * 0.72f, cy - r, 1);
        gb_pt(g, cx - r * 0.72f, cy + r, 1);
    } else if (dir == 2) { // Down
        gb_pt(g, cx, cy - r, 1);
        gb_pt(g, cx - r, cy + r * 0.72f, 1);
        gb_pt(g, cx + r, cy + r * 0.72f, 1);
    } else { // Left
        gb_pt(g, cx - r, cy, 1);
        gb_pt(g, cx + r * 0.72f, cy + r, 1);
        gb_pt(g, cx + r * 0.72f, cy - r, 1);
    }
    gb_end_contour(g);
    *adv_out = 1130;
    *lsb_out = 60;
}

// highlight: 0 = neutral mouse, 1 = LMB, 2 = RMB, 3 = MMB
static void build_mouse_icon(GlyphBuild* g, int highlight, u16* adv_out, s16* lsb_out) {
    gb_init(g);
    float x0 = 90.0f, x1 = 790.0f;
    float y0 = k_cap_y0, y1 = k_cap_y1;
    float cx = (x0 + x1) * 0.5f;
    float border = 66.0f;
    float r = 320.0f;

    // Outer mouse shell + inner cutout
    gb_rounded_rect(g, x0, y0, x1, y1, r, 0);
    gb_rounded_rect(g, x0 + border, y0 + border, x1 - border, y1 - border, r - border, 1);

    // Horizontal divider between buttons and lower body
    gb_rounded_rect(g, x0 + border - 8.0f, 385.0f, x1 - border + 8.0f, 445.0f, 0.0f, 0);
    // Vertical divider between LMB and RMB
    gb_rounded_rect(g, cx - 28.0f, 440.0f, cx + 28.0f, y1 - border + 8.0f, 0.0f, 0);

    // Highlight active button
    if (highlight == 1) { // LMB (top-left quadrant filled)
        gb_rounded_rect4(g, x0 + border + 26.0f, 472.0f, cx - 48.0f, y1 - border - 26.0f,
                         200.0f, 12.0f, 12.0f, 12.0f, 0);
    } else if (highlight == 2) { // RMB (top-right quadrant filled)
        gb_rounded_rect4(g, cx + 48.0f, 472.0f, x1 - border - 26.0f, y1 - border - 26.0f,
                         12.0f, 200.0f, 12.0f, 12.0f, 0);
    } else if (highlight == 3) { // MMB (scroll wheel capsule filled)
        gb_rounded_rect(g, cx - 64.0f, 515.0f, cx + 64.0f, 755.0f, 62.0f, 0);
    }

    *adv_out = 890;
    *lsb_out = 90;
}

// ---- Serialize GlyphBuild to a TrueType simple glyf record (padded to 4 bytes) ----
static u8* serialize_glyf(const GlyphBuild* g, u32* len_out, s16 bbox_out[4]) {
    if (g->ncontours == 0 || g->npts == 0) {
        *len_out = 0;
        bbox_out[0] = bbox_out[1] = bbox_out[2] = bbox_out[3] = 0;
        return NULL;
    }
    s16 xmin = g->pts[0].x, xmax = g->pts[0].x;
    s16 ymin = g->pts[0].y, ymax = g->pts[0].y;
    for (int i = 1; i < g->npts; i++) {
        if (g->pts[i].x < xmin) xmin = g->pts[i].x;
        if (g->pts[i].x > xmax) xmax = g->pts[i].x;
        if (g->pts[i].y < ymin) ymin = g->pts[i].y;
        if (g->pts[i].y > ymax) ymax = g->pts[i].y;
    }
    bbox_out[0] = xmin; bbox_out[1] = ymin; bbox_out[2] = xmax; bbox_out[3] = ymax;

    // Header (10) + endPtsOfContours (2*nc) + instructionLength (2) + flags (np) + x (2*np) + y (2*np)
    u32 raw = 10u + (u32)g->ncontours * 2u + 2u + (u32)g->npts * 5u;
    u32 padded = (raw + 3u) & ~3u;
    u8* out = calloc(1, padded);
    if (!out) { *len_out = 0; return NULL; }

    u8* p = out;
    wrs16(p, (s16)g->ncontours); p += 2;
    wrs16(p, xmin); p += 2;
    wrs16(p, ymin); p += 2;
    wrs16(p, xmax); p += 2;
    wrs16(p, ymax); p += 2;
    for (int i = 0; i < g->ncontours; i++) { wr16(p, g->ends[i]); p += 2; }
    wr16(p, 0); p += 2; // instructionLength = 0 (no stale hinting bytecode)
    for (int i = 0; i < g->npts; i++) { *p++ = g->pts[i].on ? 0x01u : 0x00u; }
    s16 prev = 0;
    for (int i = 0; i < g->npts; i++) {
        s16 d = (s16)(g->pts[i].x - prev);
        wrs16(p, d); p += 2;
        prev = g->pts[i].x;
    }
    prev = 0;
    for (int i = 0; i < g->npts; i++) {
        s16 d = (s16)(g->pts[i].y - prev);
        wrs16(p, d); p += 2;
        prev = g->pts[i].y;
    }
    *len_out = padded;
    return out;
}

// ---- Physical PC bind code -> pre-baked PUA glyph codepoint (U+E200..U+E259) ----
u16 d1_glyphs_cp_for_bind(u16 sc) {
    if (sc >= 4 && sc <= 29) return (u16)(D1_PC_CP_A + (sc - 4));
    if (sc >= 30 && sc <= 38) return (u16)(D1_PC_CP_0 + 1 + (sc - 30));
    if (sc >= 58 && sc <= 69) return (u16)(D1_PC_CP_F1 + (sc - 58));
    if (sc >= 89 && sc <= 97) return (u16)(D1_PC_CP_0 + 1 + (sc - 89));
    switch (sc) {
    case 39: case 98: return D1_PC_CP_0;
    case 40: case 88: return D1_PC_CP_ENTER;
    case 41: return D1_PC_CP_ESC;
    case 42: return D1_PC_CP_BKSP;
    case 43: return D1_PC_CP_TAB;
    case 44: return D1_PC_CP_SPACE;
    case 45: return D1_PC_CP_MINUS;
    case 46: return D1_PC_CP_EQUAL;
    case 47: return D1_PC_CP_LBRACK;
    case 48: return D1_PC_CP_RBRACK;
    case 49: return D1_PC_CP_BSLASH;
    case 51: return D1_PC_CP_SEMI;
    case 52: return D1_PC_CP_APOS;
    case 53: return D1_PC_CP_GRAVE;
    case 54: return D1_PC_CP_COMMA;
    case 55: return D1_PC_CP_PERIOD;
    case 56: return D1_PC_CP_SLASH;
    case 57: return D1_PC_CP_CAPS;
    case 73: return D1_PC_CP_INS;
    case 74: return D1_PC_CP_HOME;
    case 75: return D1_PC_CP_PGUP;
    case 76: return D1_PC_CP_DEL;
    case 77: return D1_PC_CP_END;
    case 78: return D1_PC_CP_PGDN;
    case 79: return D1_PC_CP_RIGHT;
    case 80: return D1_PC_CP_LEFT;
    case 81: return D1_PC_CP_DOWN;
    case 82: return D1_PC_CP_UP;
    case 224: case 228: return D1_PC_CP_CTRL;
    case 225: case 229: return D1_PC_CP_SHIFT;
    case 226: case 230: return D1_PC_CP_ALT;
    case D1_BIND_LMB: return D1_PC_CP_LMB;
    case D1_BIND_RMB: return D1_PC_CP_RMB;
    case D1_BIND_MMB: return D1_PC_CP_MMB;
    case D1_BIND_MB4: return D1_PC_CP_M4;
    case D1_BIND_MB5: return D1_PC_CP_M5;
    case D1_BIND_MWU: return D1_PC_CP_MWU;
    case D1_BIND_MWD: return D1_PC_CP_MWD;
    default: return 0;
    }
}

u16 d1_glyphs_cp_for_action(int action_idx, u16 prefer_sc, u16 fallback_cp) {
    if (action_idx >= 0 && action_idx < D1_NACT) {
        u16 k0 = g_set.keys[action_idx][0], k1 = g_set.keys[action_idx][1];
        u16 sc = (prefer_sc && (k0 == prefer_sc || k1 == prefer_sc)) ? prefer_sc : (k0 ? k0 : k1);
        u16 cp = d1_glyphs_cp_for_bind(sc);
        if (cp) return cp;
    }
    return fallback_cp ? fallback_cp : D1_PC_CP_QMARK;
}

// ---- Parse cmap format 4 (platform 3/1 or 0/3) to extract all existing BMP mappings ----
static int cmap_extract_bmp(const u8* cmap, u32 clen, u16* cp_to_gid) {
    if (!cmap || clen < 4) return 0;
    u16 nsub = rd16(cmap + 2);
    for (u16 i = 0; i < nsub; i++) {
        if ((u32)(4 + (i + 1) * 8) > clen) break;
        u16 pid = rd16(cmap + 4 + i * 8);
        u16 eid = rd16(cmap + 6 + i * 8);
        u32 sub = rd32(cmap + 8 + i * 8);
        if (!((pid == 3 && eid == 1) || (pid == 0 && eid == 3))) continue;
        if (sub + 14 > clen) continue;
        if (rd16(cmap + sub) != 4) continue;
        u16 seg2 = rd16(cmap + sub + 6);
        u16 segs = seg2 / 2;
        u32 end_off = sub + 14;
        u32 start_off = end_off + seg2 + 2;
        u32 delta_off = start_off + seg2;
        u32 range_off = delta_off + seg2;
        if (range_off + seg2 > clen) continue;
        int found = 0;
        for (u16 s = 0; s < segs; s++) {
            u16 ec = rd16(cmap + end_off + s * 2);
            u16 sc = rd16(cmap + start_off + s * 2);
            if (sc == 0xFFFF) break;
            s16 delta = rds16(cmap + delta_off + s * 2);
            u16 ro = rd16(cmap + range_off + s * 2);
            for (u32 cp = sc; cp <= ec && cp < 0xFFFFu; cp++) {
                u16 gid = 0;
                if (ro == 0) {
                    gid = (u16)(cp + delta);
                } else {
                    u32 idx_off = range_off + s * 2 + ro + (cp - sc) * 2u;
                    if (idx_off + 2 <= clen) {
                        u16 raw = rd16(cmap + idx_off);
                        gid = raw ? (u16)(raw + delta) : 0;
                    }
                }
                if (gid) {
                    cp_to_gid[cp] = gid;
                    found++;
                }
            }
        }
        if (found > 0) return found;
    }
    return 0;
}

// Build a clean TrueType cmap table (platform 0/3 + platform 3/1 pointing to one format-4 subtable).
static u8* cmap_build_format4(const u16* cp_to_gid, u32* len_out) {
    typedef struct { u16 start, end; s16 delta; } Seg;
    Seg* segs = malloc(4096 * sizeof *segs);
    if (!segs) return NULL;
    u32 nsegs = 0;
    u32 cp = 0;
    while (cp < 0xFFFFu && nsegs < 4094) {
        if (!cp_to_gid[cp]) { cp++; continue; }
        u16 start = (u16)cp;
        u16 g0 = cp_to_gid[cp];
        s16 delta = (s16)(g0 - start);
        u32 end = cp;
        while (end + 1 < 0xFFFFu && cp_to_gid[end + 1] &&
               (u16)(end + 1 + (u16)delta) == cp_to_gid[end + 1]) {
            end++;
        }
        segs[nsegs++] = (Seg){start, (u16)end, delta};
        cp = end + 1;
    }
    segs[nsegs++] = (Seg){0xFFFFu, 0xFFFFu, 1};

    u16 seg_count = (u16)nsegs;
    u16 seg2 = (u16)(seg_count * 2u);
    u16 sr = 1, es = 0;
    while ((u16)(sr * 2u) <= seg_count) { sr *= 2u; es++; }
    sr *= 2u;
    u16 rs = (u16)(seg2 - sr);

    u32 sub_len = 16u + (u32)seg_count * 8u;
    u32 hdr_len = 4u + 2u * 8u; // 2 encoding records: (0,3) and (3,1)
    u32 total = hdr_len + sub_len;
    u8* out = calloc(1, total);
    if (!out) { free(segs); return NULL; }

    // cmap header
    wr16(out + 0, 0);
    wr16(out + 2, 2);
    // record 0: Unicode BMP (platform 0, encoding 3)
    wr16(out + 4, 0); wr16(out + 6, 3); wr32(out + 8, hdr_len);
    // record 1: Windows Unicode BMP (platform 3, encoding 1)
    wr16(out + 12, 3); wr16(out + 14, 1); wr32(out + 16, hdr_len);

    // format 4 subtable
    u8* s = out + hdr_len;
    wr16(s + 0, 4);
    wr16(s + 2, (u16)sub_len);
    wr16(s + 4, 0);
    wr16(s + 6, seg2);
    wr16(s + 8, sr);
    wr16(s + 10, es);
    wr16(s + 12, rs);

    u8* p_end = s + 14;
    u8* p_start = p_end + seg2 + 2;
    u8* p_delta = p_start + seg2;
    u8* p_range = p_delta + seg2;
    for (u16 i = 0; i < seg_count; i++) {
        wr16(p_end + i * 2u, segs[i].end);
        wr16(p_start + i * 2u, segs[i].start);
        wrs16(p_delta + i * 2u, segs[i].delta);
        wr16(p_range + i * 2u, 0);
    }
    free(segs);
    *len_out = total;
    return out;
}

typedef struct {
    u32 tag;
    u8* data;
    u32 len;
    int owned;
} TtfTable;

static int cmp_table(const void* a, const void* b) {
    u32 ta = ((const TtfTable*)a)->tag, tb = ((const TtfTable*)b)->tag;
    return (ta > tb) - (ta < tb);
}

static u32 mktag(const char s[4]) {
    return ((u32)(u8)s[0] << 24) | ((u32)(u8)s[1] << 16) | ((u32)(u8)s[2] << 8) | (u8)s[3];
}

// Appends a dedicated PC KBM glyph range (U+E200..U+E21F) to `src_ttf` into `out_buf`/`out_len`,
// preserving ALL original PS4 controller glyphs (U+E000..U+E026) and weapon/element icons
// (U+E052, U+E100..U+E153) bit-for-bit so Controller and KBM each have their own glyph set.
int d1_glyphs_patch_ttf(const u8* src, u32 src_len, const char* font_dir, u8** out_buf, u32* out_len) {
    *out_buf = NULL;
    *out_len = 0;
    if (!src || src_len < 64) return -1;
    u32 sfnt = rd32(src);
    if (sfnt != 0x00010000u && sfnt != 0x74727565u) return -1;
    u16 ntables = rd16(src + 4);
    if (ntables == 0 || ntables > 64 || (u32)(12 + ntables * 16) > src_len) return -1;

    const u8 *t_head = NULL, *t_hhea = NULL, *t_maxp = NULL, *t_hmtx = NULL;
    const u8 *t_loca = NULL, *t_glyf = NULL, *t_cmap = NULL, *t_post = NULL;
    u32 l_head = 0, l_hhea = 0, l_maxp = 0, l_hmtx = 0, l_loca = 0, l_glyf = 0, l_cmap = 0, l_post = 0;

    TtfTable kept[64];
    int nkept = 0;
    const u32 TAG_HEAD = mktag("head"), TAG_HHEA = mktag("hhea"), TAG_MAXP = mktag("maxp");
    const u32 TAG_HMTX = mktag("hmtx"), TAG_LOCA = mktag("loca"), TAG_GLYF = mktag("glyf");
    const u32 TAG_CMAP = mktag("cmap"), TAG_POST = mktag("post");
    // Drop stale precomputed device-width caches so FreeType uses our updated hmtx advances.
    const u32 TAG_HDMX = mktag("hdmx"), TAG_LTSH = mktag("LTSH"), TAG_VDMX = mktag("VDMX");

    for (u16 i = 0; i < ntables; i++) {
        const u8* e = src + 12 + i * 16;
        u32 tag = rd32(e);
        u32 off = rd32(e + 8);
        u32 len = rd32(e + 12);
        if (off > src_len || len > src_len - off) return -1;
        if (tag == TAG_HEAD) { t_head = src + off; l_head = len; }
        else if (tag == TAG_HHEA) { t_hhea = src + off; l_hhea = len; }
        else if (tag == TAG_MAXP) { t_maxp = src + off; l_maxp = len; }
        else if (tag == TAG_HMTX) { t_hmtx = src + off; l_hmtx = len; }
        else if (tag == TAG_LOCA) { t_loca = src + off; l_loca = len; }
        else if (tag == TAG_GLYF) { t_glyf = src + off; l_glyf = len; }
        else if (tag == TAG_CMAP) { t_cmap = src + off; l_cmap = len; }
        else if (tag == TAG_POST) { t_post = src + off; l_post = len; }
        if (tag == TAG_HDMX || tag == TAG_LTSH || tag == TAG_VDMX) continue;
        kept[nkept++] = (TtfTable){tag, (u8*)(uintptr_t)(src + off), len, 0};
    }
    if (!t_head || l_head < 54 || !t_hhea || l_hhea < 36 || !t_maxp || l_maxp < 6 ||
        !t_hmtx || !t_loca || !t_glyf || !t_cmap)
        return -1;

    u16 orig_nglyphs = rd16(t_maxp + 4);
    u16 nhm = rd16(t_hhea + 34);
    s16 idx_fmt = rds16(t_head + 50);
    if (orig_nglyphs == 0 || orig_nglyphs > 4000 || nhm == 0 || nhm > orig_nglyphs) return -1;
    u32 loca_need = (idx_fmt == 0) ? ((u32)(orig_nglyphs + 1) * 2u) : ((u32)(orig_nglyphs + 1) * 4u);
    if (l_loca < loca_need || l_hmtx < (u32)nhm * 4u) return -1;

    // Complete pre-baked PC KBM glyph atlas appended at U+E200..U+E259 (PS4 U+E000..U+E026 stay
    // untouched). Decoupled from specific actions so live cvars.xml / F10 keybind changes update
    // every on-screen glyph immediately without rebuilding or reloading the font.
    typedef struct {
        u16 cp;
        int kind; // 0 = keycap label, 2 = mouse icon, 3 = arrow keycap, 4 = empty, 5 = enter arrow
        const char* label;
        int param;
    } GlyphSpec;

    static const GlyphSpec specs[] = {
        {D1_PC_CP_ENTER,  5, NULL,    0},
        {D1_PC_CP_ESC,    0, "Esc",   0},
        {D1_PC_CP_SPACE,  0, "Space", 0},
        {D1_PC_CP_TAB,    0, "Tab",   0},
        {D1_PC_CP_SHIFT,  0, "Shift", 0},
        {D1_PC_CP_CTRL,   0, "Ctrl",  0},
        {D1_PC_CP_ALT,    0, "Alt",   0},
        {D1_PC_CP_BKSP,   0, "Bksp",  0},
        {D1_PC_CP_CAPS,   0, "Caps",  0},
        {D1_PC_CP_WASD,   0, "WASD",  0},
        {D1_PC_CP_LMB,    2, NULL,    1},
        {D1_PC_CP_RMB,    2, NULL,    2},
        {D1_PC_CP_MMB,    2, NULL,    3},
        {D1_PC_CP_MOUSE,  2, NULL,    0},
        {D1_PC_CP_M4,     0, "M4",    0},
        {D1_PC_CP_M5,     0, "M5",    0},
        {D1_PC_CP_MWU,    0, "MWU",   0},
        {D1_PC_CP_MWD,    0, "MWD",   0},
        {D1_PC_CP_UP,     3, NULL,    0},
        {D1_PC_CP_RIGHT,  3, NULL,    1},
        {D1_PC_CP_DOWN,   3, NULL,    2},
        {D1_PC_CP_LEFT,   3, NULL,    3},
        {D1_PC_CP_MINUS,  0, "-",     0},
        {D1_PC_CP_EQUAL,  0, "=",     0},
        {D1_PC_CP_LBRACK, 0, "[",     0},
        {D1_PC_CP_RBRACK, 0, "]",     0},
        {D1_PC_CP_BSLASH, 0, "\\",    0},
        {D1_PC_CP_SEMI,   0, ";",     0},
        {D1_PC_CP_APOS,   0, "'",     0},
        {D1_PC_CP_GRAVE,  0, "`",     0},
        {D1_PC_CP_EMPTY,  4, NULL,    0},
        {D1_PC_CP_A +  0, 0, "A", 0}, {D1_PC_CP_A +  1, 0, "B", 0}, {D1_PC_CP_A +  2, 0, "C", 0},
        {D1_PC_CP_A +  3, 0, "D", 0}, {D1_PC_CP_A +  4, 0, "E", 0}, {D1_PC_CP_A +  5, 0, "F", 0},
        {D1_PC_CP_A +  6, 0, "G", 0}, {D1_PC_CP_A +  7, 0, "H", 0}, {D1_PC_CP_A +  8, 0, "I", 0},
        {D1_PC_CP_A +  9, 0, "J", 0}, {D1_PC_CP_A + 10, 0, "K", 0}, {D1_PC_CP_A + 11, 0, "L", 0},
        {D1_PC_CP_A + 12, 0, "M", 0}, {D1_PC_CP_A + 13, 0, "N", 0}, {D1_PC_CP_A + 14, 0, "O", 0},
        {D1_PC_CP_A + 15, 0, "P", 0}, {D1_PC_CP_A + 16, 0, "Q", 0}, {D1_PC_CP_A + 17, 0, "R", 0},
        {D1_PC_CP_A + 18, 0, "S", 0}, {D1_PC_CP_A + 19, 0, "T", 0}, {D1_PC_CP_A + 20, 0, "U", 0},
        {D1_PC_CP_A + 21, 0, "V", 0}, {D1_PC_CP_A + 22, 0, "W", 0}, {D1_PC_CP_A + 23, 0, "X", 0},
        {D1_PC_CP_A + 24, 0, "Y", 0}, {D1_PC_CP_A + 25, 0, "Z", 0},
        {D1_PC_CP_0 +  0, 0, "0", 0}, {D1_PC_CP_0 +  1, 0, "1", 0}, {D1_PC_CP_0 +  2, 0, "2", 0},
        {D1_PC_CP_0 +  3, 0, "3", 0}, {D1_PC_CP_0 +  4, 0, "4", 0}, {D1_PC_CP_0 +  5, 0, "5", 0},
        {D1_PC_CP_0 +  6, 0, "6", 0}, {D1_PC_CP_0 +  7, 0, "7", 0}, {D1_PC_CP_0 +  8, 0, "8", 0},
        {D1_PC_CP_0 +  9, 0, "9", 0},
        {D1_PC_CP_F1 +  0, 0, "F1",  0}, {D1_PC_CP_F1 +  1, 0, "F2",  0}, {D1_PC_CP_F1 +  2, 0, "F3",  0},
        {D1_PC_CP_F1 +  3, 0, "F4",  0}, {D1_PC_CP_F1 +  4, 0, "F5",  0}, {D1_PC_CP_F1 +  5, 0, "F6",  0},
        {D1_PC_CP_F1 +  6, 0, "F7",  0}, {D1_PC_CP_F1 +  7, 0, "F8",  0}, {D1_PC_CP_F1 +  8, 0, "F9",  0},
        {D1_PC_CP_F1 +  9, 0, "F10", 0}, {D1_PC_CP_F1 + 10, 0, "F11", 0}, {D1_PC_CP_F1 + 11, 0, "F12", 0},
        {D1_PC_CP_COMMA,  0, ",",    0},
        {D1_PC_CP_PERIOD, 0, ".",    0},
        {D1_PC_CP_SLASH,  0, "/",    0},
        {D1_PC_CP_INS,    0, "Ins",  0},
        {D1_PC_CP_DEL,    0, "Del",  0},
        {D1_PC_CP_HOME,   0, "Home", 0},
        {D1_PC_CP_END,    0, "End",  0},
        {D1_PC_CP_PGUP,   0, "PgUp", 0},
        {D1_PC_CP_PGDN,   0, "PgDn", 0},
        {D1_PC_CP_QMARK,  0, "?",    0},
    };
    const u16 nspecs = (u16)(sizeof specs / sizeof *specs);
    u16 nglyphs = (u16)(orig_nglyphs + nspecs);

    u16* cp_to_gid = calloc(65536, sizeof(u16));
    u8** gdata = calloc(nglyphs, sizeof(u8*));
    u32* glen = calloc(nglyphs, sizeof(u32));
    u8* gown = calloc(nglyphs, 1);
    u16* gadv = calloc(nglyphs, sizeof(u16));
    s16* glsb = calloc(nglyphs, sizeof(s16));
    if (!cp_to_gid || !gdata || !glen || !gown || !gadv || !glsb) {
        free(cp_to_gid); free(gdata); free(glen); free(gown); free(gadv); free(glsb);
        return -1;
    }

    if (cmap_extract_bmp(t_cmap, l_cmap, cp_to_gid) <= 0) {
        free(cp_to_gid); free(gdata); free(glen); free(gown); free(gadv); free(glsb);
        return -1;
    }

    // Load original glyph slices and horizontal metrics untouched.
    u16 last_adv = rd16(t_hmtx + (u32)(nhm - 1) * 4u);
    for (u16 gid = 0; gid < orig_nglyphs; gid++) {
        u32 o0, o1;
        if (idx_fmt == 0) {
            o0 = (u32)rd16(t_loca + gid * 2u) * 2u;
            o1 = (u32)rd16(t_loca + (gid + 1) * 2u) * 2u;
        } else {
            o0 = rd32(t_loca + gid * 4u);
            o1 = rd32(t_loca + (gid + 1) * 4u);
        }
        if (o1 < o0 || o1 > l_glyf) { o0 = o1 = 0; }
        gdata[gid] = (u8*)(uintptr_t)(t_glyf + o0);
        glen[gid] = o1 - o0;
        if (gid < nhm) {
            gadv[gid] = rd16(t_hmtx + gid * 4u);
            glsb[gid] = rds16(t_hmtx + gid * 4u + 2u);
        } else {
            gadv[gid] = last_adv;
            u32 lsb_off = (u32)nhm * 4u + (u32)(gid - nhm) * 2u;
            glsb[gid] = (lsb_off + 2u <= l_hmtx) ? rds16(t_hmtx + lsb_off) : 0;
        }
    }

    LabelFont lf;
    load_label_font(&lf, font_dir);

    u16 max_pts = (l_maxp >= 8) ? rd16(t_maxp + 6) : 0;
    u16 max_contours = (l_maxp >= 10) ? rd16(t_maxp + 8) : 0;
    s16 head_bbox[4] = {rds16(t_head + 36), rds16(t_head + 38), rds16(t_head + 40), rds16(t_head + 42)};

    GlyphBuild gb;
    int added = 0;
    for (u16 i = 0; i < nspecs; i++) {
        u16 gid = (u16)(orig_nglyphs + i);
        u16 adv = 0;
        s16 lsb = 0;
        if (specs[i].kind == 4) {
            gb_init(&gb);
            adv = 0; lsb = 0;
        } else if (specs[i].kind == 5) {
            build_enter_keycap(&gb, &adv, &lsb);
        } else if (specs[i].kind == 2) {
            build_mouse_icon(&gb, specs[i].param, &adv, &lsb);
        } else if (specs[i].kind == 3) {
            build_arrow_keycap(&gb, specs[i].param, &adv, &lsb);
        } else {
            build_keycap(&gb, &lf, specs[i].label, &adv, &lsb);
        }

        s16 bbox[4] = {0};
        u32 new_len = 0;
        u8* new_bytes = serialize_glyf(&gb, &new_len, bbox);
        gdata[gid] = new_bytes;
        glen[gid] = new_len;
        gown[gid] = 1;
        gadv[gid] = adv;
        glsb[gid] = lsb;
        cp_to_gid[specs[i].cp] = gid;
        if (gb.npts > max_pts) max_pts = (u16)gb.npts;
        if (gb.ncontours > max_contours) max_contours = (u16)gb.ncontours;
        if (new_len) {
            if (bbox[0] < head_bbox[0]) head_bbox[0] = bbox[0];
            if (bbox[1] < head_bbox[1]) head_bbox[1] = bbox[1];
            if (bbox[2] > head_bbox[2]) head_bbox[2] = bbox[2];
            if (bbox[3] > head_bbox[3]) head_bbox[3] = bbox[3];
        }
        added++;
    }

    free_label_font(&lf);

    u32 new_cmap_len = 0;
    u8* new_cmap = cmap_build_format4(cp_to_gid, &new_cmap_len);
    free(cp_to_gid);
    if (!new_cmap) {
        for (u16 gid = 0; gid < nglyphs; gid++) if (gown[gid]) free(gdata[gid]);
        free(gdata); free(glen); free(gown); free(gadv); free(glsb);
        return -1;
    }

    // Rebuild glyf, loca (32-bit format = 1), hmtx (full nglyphs entries), head, hhea, maxp, post.
    u32 total_glyf = 0;
    for (u16 gid = 0; gid < nglyphs; gid++)
        total_glyf += (glen[gid] + 3u) & ~3u;
    if (total_glyf == 0) total_glyf = 4;

    u8* new_glyf = calloc(1, total_glyf);
    u32 new_loca_len = (u32)(nglyphs + 1) * 4u;
    u8* new_loca = calloc(1, new_loca_len);
    u32 new_hmtx_len = (u32)nglyphs * 4u;
    u8* new_hmtx = calloc(1, new_hmtx_len);
    u8* new_head = malloc(l_head);
    u8* new_hhea = malloc(l_hhea);
    u8* new_maxp = malloc(l_maxp);
    u8* new_post = NULL;
    u32 new_post_len = 0;
    if (t_post && l_post >= 32 && rd32(t_post) == 0x00020000u) {
        // Convert format 2.0 post table to format 3.0 (no glyph name table) so post never
        // disagrees with maxp.numGlyphs after appending the U+E200..U+E21F PC glyph block.
        new_post_len = 32;
        new_post = malloc(32);
        if (new_post) {
            memcpy(new_post, t_post, 32);
            wr32(new_post, 0x00030000u);
        }
    }
    if (!new_glyf || !new_loca || !new_hmtx || !new_head || !new_hhea || !new_maxp) {
        for (u16 gid = 0; gid < nglyphs; gid++) if (gown[gid]) free(gdata[gid]);
        free(gdata); free(glen); free(gown); free(gadv); free(glsb);
        free(new_cmap); free(new_glyf); free(new_loca); free(new_hmtx);
        free(new_head); free(new_hhea); free(new_maxp); free(new_post);
        return -1;
    }

    u32 cur = 0;
    u16 max_adv = 0;
    for (u16 gid = 0; gid < nglyphs; gid++) {
        wr32(new_loca + gid * 4u, cur);
        if (glen[gid] && gdata[gid]) {
            memcpy(new_glyf + cur, gdata[gid], glen[gid]);
            cur += (glen[gid] + 3u) & ~3u;
        }
        wr16(new_hmtx + gid * 4u, gadv[gid]);
        wrs16(new_hmtx + gid * 4u + 2u, glsb[gid]);
        if (gadv[gid] > max_adv) max_adv = gadv[gid];
        if (gown[gid]) free(gdata[gid]);
    }
    wr32(new_loca + (u32)nglyphs * 4u, cur);
    free(gdata); free(glen); free(gown); free(gadv); free(glsb);

    memcpy(new_head, t_head, l_head);
    wr32(new_head + 8, 0); // checkSumAdjustment cleared before whole-file checksum
    wrs16(new_head + 36, head_bbox[0]);
    wrs16(new_head + 38, head_bbox[1]);
    wrs16(new_head + 40, head_bbox[2]);
    wrs16(new_head + 42, head_bbox[3]);
    wrs16(new_head + 50, 1); // indexToLocFormat = 1 (32-bit loca)

    memcpy(new_hhea, t_hhea, l_hhea);
    wr16(new_hhea + 10, max_adv);
    wr16(new_hhea + 34, nglyphs); // numberOfHMetrics = nglyphs

    memcpy(new_maxp, t_maxp, l_maxp);
    wr16(new_maxp + 4, nglyphs);
    if (l_maxp >= 10) {
        wr16(new_maxp + 6, max_pts);
        wr16(new_maxp + 8, max_contours);
    }

    for (int i = 0; i < nkept; i++) {
        if (kept[i].tag == TAG_GLYF) { kept[i].data = new_glyf; kept[i].len = cur ? cur : 4; kept[i].owned = 1; }
        else if (kept[i].tag == TAG_LOCA) { kept[i].data = new_loca; kept[i].len = new_loca_len; kept[i].owned = 1; }
        else if (kept[i].tag == TAG_HMTX) { kept[i].data = new_hmtx; kept[i].len = new_hmtx_len; kept[i].owned = 1; }
        else if (kept[i].tag == TAG_HEAD) { kept[i].data = new_head; kept[i].len = l_head; kept[i].owned = 1; }
        else if (kept[i].tag == TAG_HHEA) { kept[i].data = new_hhea; kept[i].len = l_hhea; kept[i].owned = 1; }
        else if (kept[i].tag == TAG_MAXP) { kept[i].data = new_maxp; kept[i].len = l_maxp; kept[i].owned = 1; }
        else if (kept[i].tag == TAG_CMAP) { kept[i].data = new_cmap; kept[i].len = new_cmap_len; kept[i].owned = 1; }
        else if (kept[i].tag == TAG_POST && new_post) { kept[i].data = new_post; kept[i].len = new_post_len; kept[i].owned = 1; }
    }
    qsort(kept, (size_t)nkept, sizeof *kept, cmp_table);

    u32 header_len = 12u + (u32)nkept * 16u;
    u32 total_len = header_len;
    for (int i = 0; i < nkept; i++) total_len += (kept[i].len + 3u) & ~3u;

    u8* font = calloc(1, total_len);
    if (!font) {
        for (int i = 0; i < nkept; i++) if (kept[i].owned) free(kept[i].data);
        return -1;
    }

    // Offset subtable
    u16 search_range = 1, entry_sel = 0;
    while ((u16)(search_range * 2) <= (u16)nkept) { search_range *= 2; entry_sel++; }
    wr32(font + 0, 0x00010000u);
    wr16(font + 4, (u16)nkept);
    wr16(font + 6, (u16)(search_range * 16));
    wr16(font + 8, entry_sel);
    wr16(font + 10, (u16)(nkept * 16 - search_range * 16));

    u32 data_off = header_len;
    u32 head_off = 0;
    for (int i = 0; i < nkept; i++) {
        u8* rec = font + 12 + i * 16;
        wr32(rec + 0, kept[i].tag);
        wr32(rec + 4, ttf_checksum(kept[i].data, kept[i].len));
        wr32(rec + 8, data_off);
        wr32(rec + 12, kept[i].len);
        memcpy(font + data_off, kept[i].data, kept[i].len);
        if (kept[i].tag == TAG_HEAD) head_off = data_off;
        data_off += (kept[i].len + 3u) & ~3u;
        if (kept[i].owned) free(kept[i].data);
    }

    if (head_off) {
        u32 adj = 0xB1B0AFBAu - ttf_checksum(font, total_len);
        wr32(font + head_off + 8, adj);
    }

    *out_buf = font;
    *out_len = total_len;
    return added;
}

// ---- Path interception hook called from hle_kernel.c ----
static pthread_mutex_t g_glyph_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_glyph_built;
static time_t g_glyph_src_mtime;
static off_t g_glyph_src_size;

int d1_glyphs_active(void) {
    const char* e = getenv("D1_PC_GLYPHS");
    if (e && *e) return strcmp(e, "0") != 0 && strcasecmp(e, "false") != 0 && strcasecmp(e, "off") != 0;
    return g_set.mouse != 0;
}

static int pc_glyphs_enabled(void) { return d1_glyphs_active(); }

static const char* last_sep(const char* p) {
    const char* s1 = strrchr(p, '/');
    const char* s2 = strrchr(p, '\\');
    return (!s1 || (s2 && s2 > s1)) ? s2 : s1;
}

static int is_ps4_symbols_font(const char* p) {
    if (!p) return 0;
    const char* base = last_sep(p);
    base = base ? base + 1 : p;
    return strcasecmp(base, "destiny_symbols_ps4.ttf") == 0;
}

const char* d1_glyphs_resolve_path(const char* host_path, int is_write, char* out, size_t out_n) {
    if (!is_ps4_symbols_font(host_path)) return host_path;
    const char* slash = last_sep(host_path);
    if (!slash) return host_path;
    char font_dir[4096];
    int fn = snprintf(font_dir, sizeof font_dir, "%.*s", (int)(slash - host_path), host_path);
    if (fn < 0 || (size_t)fn >= sizeof font_dir) return host_path;

    // Cache the synthesized dual-device font in <user dir> so the game directory stays read-only.
    const char* cache_dir = (g_userdir && g_userdir[0]) ? g_userdir : font_dir;
    char pc_path[4096];
    int pn = snprintf(pc_path, sizeof pc_path, "%s/destiny_symbols_pc.ttf", cache_dir);
    if (pn < 0 || (size_t)pn >= sizeof pc_path || (size_t)pn >= out_n) return host_path;

    pthread_mutex_lock(&g_glyph_mu);
    if (is_write) {
        unlink(pc_path);
        g_glyph_built = 0;
        pthread_mutex_unlock(&g_glyph_mu);
        return host_path;
    }
    if (!pc_glyphs_enabled()) {
        pthread_mutex_unlock(&g_glyph_mu);
        return host_path;
    }

    struct stat st;
    if (stat(host_path, &st) != 0 || st.st_size < 64 || st.st_size > 16 * 1024 * 1024) {
        pthread_mutex_unlock(&g_glyph_mu);
        return host_path;
    }
    if (!g_glyph_built || st.st_mtime != g_glyph_src_mtime || st.st_size != g_glyph_src_size ||
        access(pc_path, R_OK) != 0) {
        FILE* f = fopen(host_path, "rb");
        if (f) {
            u8* src = malloc((size_t)st.st_size);
            if (src && fread(src, 1, (size_t)st.st_size, f) == (size_t)st.st_size) {
                u8* patched = NULL;
                u32 plen = 0;
                int n = d1_glyphs_patch_ttf(src, (u32)st.st_size, font_dir, &patched, &plen);
                if (n > 0 && patched && plen) {
                    char tmp[4120];
                    snprintf(tmp, sizeof tmp, "%s.tmp", pc_path);
                    FILE* wf = fopen(tmp, "wb");
                    if (wf) {
                        int ok = fwrite(patched, 1, plen, wf) == plen;
                        if (fclose(wf) == 0 && ok && rename(tmp, pc_path) == 0) {
                            g_glyph_built = 1;
                            g_glyph_src_mtime = st.st_mtime;
                            g_glyph_src_size = st.st_size;
                            d1_log("[glyphs] synthesized dual-device PC keycap atlas (PS4 preserved, %d PC glyphs at U+E200..U+%04X, %u bytes)",
                                   n, D1_PC_CP_LAST, plen);
                        } else {
                            unlink(tmp);
                        }
                    }
                }
                free(patched);
            }
            free(src);
            fclose(f);
        }
    }
    int ok = g_glyph_built && access(pc_path, R_OK) == 0;
    pthread_mutex_unlock(&g_glyph_mu);
    if (!ok) return host_path;
    snprintf(out, out_n, "%s", pc_path);
    return out;
}
