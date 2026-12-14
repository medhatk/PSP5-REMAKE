/* PSP5 REMAKE – Lightweight multi-format framebuffer renderer for psp5_home.prx */
#ifndef HOME_FB_HEADER_H
#define HOME_FB_HEADER_H

#include <stdint.h>
#include "font_data.h"

#define HOME_FB_W 480
#define HOME_FB_H 272

#define HOME_FMT_5650 0
#define HOME_FMT_5551 1
#define HOME_FMT_4444 2
#define HOME_FMT_8888 3

typedef struct {
    void *base;
    int stride;
    int fmt;
    int w;
    int h;
} HomeFb;

uint32_t fb_mix_color(uint32_t c0, uint32_t c1, int num, int den);
uint32_t fb_with_alpha(uint32_t col, int a);

void fb_put_pixel(const HomeFb *fb, int x, int y, uint32_t abgr);
void fb_dim_fullscreen(const HomeFb *fb, uint32_t tint_abgr, int alpha);
void fb_fill_rect(const HomeFb *fb, int x, int y, int w, int h, uint32_t abgr);
void fb_fill_round_rect(const HomeFb *fb, int x, int y, int w, int h, int r,
                        uint32_t top_abgr, uint32_t bot_abgr);
void fb_stroke_round_rect(const HomeFb *fb, int x, int y, int w, int h, int r, uint32_t abgr);
void fb_draw_shadow(const HomeFb *fb, int x, int y, int w, int h, int r, int spread, int max_alpha);

void fb_fill_circle(const HomeFb *fb, int cx, int cy, int r, uint32_t abgr);
void fb_stroke_circle(const HomeFb *fb, int cx, int cy, int r, uint32_t abgr);
void fb_draw_cross(const HomeFb *fb, int cx, int cy, int half, uint32_t abgr);
void fb_draw_chevron_left(const HomeFb *fb, int cx, int cy, int size, uint32_t abgr);
void fb_draw_chevron_right(const HomeFb *fb, int cx, int cy, int size, uint32_t abgr);

int fb_text_width(const HomeFont *font, const char *s);
void fb_draw_text(const HomeFb *fb, const HomeFont *font, int x, int y, uint32_t abgr, const char *s);
void fb_draw_text_right(const HomeFb *fb, const HomeFont *font, int right_x, int y, uint32_t abgr, const char *s);
void fb_draw_text_ellipsis(const HomeFb *fb, const HomeFont *font, int x, int y, int max_w,
                           uint32_t abgr, const char *s);

#endif
