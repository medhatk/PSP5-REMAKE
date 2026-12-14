/* PSP5 REMAKE – Lightweight multi-format framebuffer renderer for psp5_home.prx */
#include "fb.h"

static inline uint32_t unpack_pixel(const HomeFb *fb, int idx)
{
    switch (fb->fmt) {
    case HOME_FMT_8888:
        return ((const uint32_t *)fb->base)[idx] | 0xFF000000u;
    case HOME_FMT_5650: {
        uint16_t p = ((const uint16_t *)fb->base)[idx];
        uint32_t r = (p & 0x1Fu);
        uint32_t g = ((p >> 5) & 0x3Fu);
        uint32_t b = ((p >> 11) & 0x1Fu);
        r = (r << 3) | (r >> 2);
        g = (g << 2) | (g >> 4);
        b = (b << 3) | (b >> 2);
        return 0xFF000000u | r | (g << 8) | (b << 16);
    }
    case HOME_FMT_5551: {
        uint16_t p = ((const uint16_t *)fb->base)[idx];
        uint32_t r = (p & 0x1Fu);
        uint32_t g = ((p >> 5) & 0x1Fu);
        uint32_t b = ((p >> 10) & 0x1Fu);
        r = (r << 3) | (r >> 2);
        g = (g << 3) | (g >> 2);
        b = (b << 3) | (b >> 2);
        return 0xFF000000u | r | (g << 8) | (b << 16);
    }
    case HOME_FMT_4444: {
        uint16_t p = ((const uint16_t *)fb->base)[idx];
        uint32_t r = (p & 0xFu) * 17u;
        uint32_t g = ((p >> 4) & 0xFu) * 17u;
        uint32_t b = ((p >> 8) & 0xFu) * 17u;
        return 0xFF000000u | r | (g << 8) | (b << 16);
    }
    default:
        return 0xFF000000u;
    }
}

static inline void pack_pixel(const HomeFb *fb, int idx, uint32_t r, uint32_t g, uint32_t b)
{
    switch (fb->fmt) {
    case HOME_FMT_8888:
        ((uint32_t *)fb->base)[idx] = 0xFF000000u | r | (g << 8) | (b << 16);
        break;
    case HOME_FMT_5650:
        ((uint16_t *)fb->base)[idx] = (uint16_t)((r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11));
        break;
    case HOME_FMT_5551:
        ((uint16_t *)fb->base)[idx] = (uint16_t)(0x8000u | (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
        break;
    case HOME_FMT_4444:
        ((uint16_t *)fb->base)[idx] = (uint16_t)(0xF000u | (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8));
        break;
    default:
        break;
    }
}

uint32_t fb_mix_color(uint32_t c0, uint32_t c1, int num, int den)
{
    if (den <= 0 || num <= 0)
        return c0;
    if (num >= den)
        return c1;
    uint32_t r0 = c0 & 0xFFu, g0 = (c0 >> 8) & 0xFFu, b0 = (c0 >> 16) & 0xFFu, a0 = (c0 >> 24) & 0xFFu;
    uint32_t r1 = c1 & 0xFFu, g1 = (c1 >> 8) & 0xFFu, b1 = (c1 >> 16) & 0xFFu, a1 = (c1 >> 24) & 0xFFu;
    uint32_t inv = (uint32_t)(den - num), t = (uint32_t)num, d = (uint32_t)den;
    uint32_t r = (r0 * inv + r1 * t + (d >> 1)) / d;
    uint32_t g = (g0 * inv + g1 * t + (d >> 1)) / d;
    uint32_t b = (b0 * inv + b1 * t + (d >> 1)) / d;
    uint32_t a = (a0 * inv + a1 * t + (d >> 1)) / d;
    return r | (g << 8) | (b << 16) | (a << 24);
}

uint32_t fb_with_alpha(uint32_t col, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (col & 0x00FFFFFFu) | ((uint32_t)a << 24);
}

static inline void blend_at(const HomeFb *fb, int idx, uint32_t sr, uint32_t sg, uint32_t sb, uint32_t a)
{
    if (a == 0)
        return;
    if (a >= 255) {
        pack_pixel(fb, idx, sr, sg, sb);
        return;
    }
    uint32_t dst = unpack_pixel(fb, idx);
    uint32_t dr = dst & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = (dst >> 16) & 0xFFu;
    uint32_t inv = 255u - a;
    uint32_t r = (sr * a + dr * inv + 127u) / 255u;
    uint32_t g = (sg * a + dg * inv + 127u) / 255u;
    uint32_t b = (sb * a + db * inv + 127u) / 255u;
    pack_pixel(fb, idx, r, g, b);
}

void fb_put_pixel(const HomeFb *fb, int x, int y, uint32_t abgr)
{
    if (!fb || !fb->base || x < 0 || y < 0 || x >= fb->w || y >= fb->h)
        return;
    uint32_t a = (abgr >> 24) & 0xFFu;
    if (!a)
        return;
    blend_at(fb, y * fb->stride + x, abgr & 0xFFu, (abgr >> 8) & 0xFFu, (abgr >> 16) & 0xFFu, a);
}

void fb_dim_fullscreen(const HomeFb *fb, uint32_t tint_abgr, int alpha)
{
    if (!fb || !fb->base || fb->stride < fb->w)
        return;
    if (alpha <= 0)
        return;
    if (alpha > 255)
        alpha = 255;
    uint32_t sr = tint_abgr & 0xFFu;
    uint32_t sg = (tint_abgr >> 8) & 0xFFu;
    uint32_t sb = (tint_abgr >> 16) & 0xFFu;
    uint32_t a = (uint32_t)alpha;
    for (int y = 0; y < fb->h; y++) {
        int row = y * fb->stride;
        for (int x = 0; x < fb->w; x++)
            blend_at(fb, row + x, sr, sg, sb, a);
    }
}

void fb_fill_rect(const HomeFb *fb, int x, int y, int w, int h, uint32_t abgr)
{
    if (!fb || !fb->base || w <= 0 || h <= 0)
        return;
    uint32_t a = (abgr >> 24) & 0xFFu;
    if (!a)
        return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w > fb->w) ? fb->w : (x + w);
    int y1 = (y + h > fb->h) ? fb->h : (y + h);
    uint32_t sr = abgr & 0xFFu, sg = (abgr >> 8) & 0xFFu, sb = (abgr >> 16) & 0xFFu;
    for (int py = y0; py < y1; py++) {
        int row = py * fb->stride;
        for (int px = x0; px < x1; px++)
            blend_at(fb, row + px, sr, sg, sb, a);
    }
}

/* Integer 4x4 subpixel coverage for a rounded corner quadrant (0..16 -> 0..255). */
static int corner_cov(int dx, int dy, int r)
{
    /* dx, dy are distances >= 0 from the corner's inner circle center in pixel units.
     * Sample 4x4 subpixels inside [dx, dx+1) x [dy, dy+1) against radius r. */
    int r4 = r * 4;
    int r4_sq = r4 * r4;
    int hits = 0;
    int bx = dx * 4;
    int by = dy * 4;
    for (int sy = 0; sy < 4; sy++) {
        int qy = by + sy;
        int qy2 = qy * qy;
        for (int sx = 0; sx < 4; sx++) {
            int qx = bx + sx;
            if (qx * qx + qy2 <= r4_sq)
                hits++;
        }
    }
    return (hits * 255 + 8) >> 4;
}

void fb_fill_round_rect(const HomeFb *fb, int x, int y, int w, int h, int r,
                        uint32_t top_abgr, uint32_t bot_abgr)
{
    if (!fb || !fb->base || w <= 0 || h <= 0)
        return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w > fb->w) ? fb->w : (x + w);
    int y1 = (y + h > fb->h) ? fb->h : (y + h);
    int hden = (h > 1) ? (h - 1) : 1;

    for (int py = y0; py < y1; py++) {
        int ly = py - y;
        uint32_t col = (top_abgr == bot_abgr) ? top_abgr : fb_mix_color(top_abgr, bot_abgr, ly, hden);
        uint32_t base_a = (col >> 24) & 0xFFu;
        if (!base_a)
            continue;
        uint32_t sr = col & 0xFFu, sg = (col >> 8) & 0xFFu, sb = (col >> 16) & 0xFFu;
        int row = py * fb->stride;

        int in_top = (ly < r);
        int in_bot = (ly >= h - r);
        if (!in_top && !in_bot) {
            for (int px = x0; px < x1; px++)
                blend_at(fb, row + px, sr, sg, sb, base_a);
            continue;
        }
        int dy = in_top ? (r - 1 - ly) : (ly - (h - r));
        for (int px = x0; px < x1; px++) {
            int lx = px - x;
            int dx = -1;
            if (lx < r)
                dx = r - 1 - lx;
            else if (lx >= w - r)
                dx = lx - (w - r);
            if (dx < 0) {
                blend_at(fb, row + px, sr, sg, sb, base_a);
            } else {
                int cov = corner_cov(dx, dy, r);
                if (cov > 0) {
                    uint32_t a = (base_a * (uint32_t)cov + 127u) / 255u;
                    blend_at(fb, row + px, sr, sg, sb, a);
                }
            }
        }
    }
}

void fb_stroke_round_rect(const HomeFb *fb, int x, int y, int w, int h, int r, uint32_t abgr)
{
    if (!fb || !fb->base || w <= 2 || h <= 2)
        return;
    uint32_t base_a = (abgr >> 24) & 0xFFu;
    if (!base_a)
        return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    uint32_t sr = abgr & 0xFFu, sg = (abgr >> 8) & 0xFFu, sb = (abgr >> 16) & 0xFFu;

    /* Straight top & bottom edges */
    fb_fill_rect(fb, x + r, y, w - 2 * r, 1, abgr);
    fb_fill_rect(fb, x + r, y + h - 1, w - 2 * r, 1, abgr);
    /* Straight left & right edges */
    fb_fill_rect(fb, x, y + r, 1, h - 2 * r, abgr);
    fb_fill_rect(fb, x + w - 1, y + r, 1, h - 2 * r, abgr);

    if (r <= 0)
        return;

    /* 4 rounded corner quadrants: ring = outer(r) - inner(r - 1) */
    int ri = (r > 1) ? (r - 1) : 0;
    for (int dy = 0; dy < r; dy++) {
        for (int dx = 0; dx < r; dx++) {
            int outer = corner_cov(dx, dy, r);
            int inner = (ri > 0) ? corner_cov(dx, dy, ri) : 0;
            int cov = outer - inner;
            if (cov <= 0)
                continue;
            uint32_t a = (base_a * (uint32_t)cov + 127u) / 255u;
            if (!a)
                continue;
            int coords[4][2] = {
                { x + (r - 1 - dx), y + (r - 1 - dy) },
                { x + (w - r + dx), y + (r - 1 - dy) },
                { x + (r - 1 - dx), y + (h - r + dy) },
                { x + (w - r + dx), y + (h - r + dy) },
            };
            for (int k = 0; k < 4; k++) {
                int px = coords[k][0], py = coords[k][1];
                if (px >= 0 && py >= 0 && px < fb->w && py < fb->h)
                    blend_at(fb, py * fb->stride + px, sr, sg, sb, a);
            }
        }
    }
}

void fb_draw_shadow(const HomeFb *fb, int x, int y, int w, int h, int r, int spread, int max_alpha)
{
    if (!fb || !fb->base || spread <= 0 || max_alpha <= 0)
        return;
    for (int i = spread; i >= 1; i--) {
        /* Quadratic falloff for soft shadow around the card exterior */
        int t = spread - i + 1;
        int a = (max_alpha * t * t) / (spread * spread * 2);
        if (a <= 0)
            continue;
        fb_stroke_round_rect(fb, x - i, y - i + 2, w + i * 2, h + i * 2, r + i, (uint32_t)a << 24);
    }
}

void fb_fill_circle(const HomeFb *fb, int cx, int cy, int r, uint32_t abgr)
{
    if (!fb || !fb->base || r <= 0)
        return;
    uint32_t base_a = (abgr >> 24) & 0xFFu;
    if (!base_a)
        return;
    uint32_t sr = abgr & 0xFFu, sg = (abgr >> 8) & 0xFFu, sb = (abgr >> 16) & 0xFFu;
    int r4 = r * 4;
    int r4_sq = r4 * r4;
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= fb->h)
            continue;
        int row = py * fb->stride;
        for (int dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            if (px < 0 || px >= fb->w)
                continue;
            int hits = 0;
            for (int sy = 0; sy < 4; sy++) {
                int qy = dy * 4 + sy - 2;
                int qy2 = qy * qy;
                for (int sx = 0; sx < 4; sx++) {
                    int qx = dx * 4 + sx - 2;
                    if (qx * qx + qy2 <= r4_sq)
                        hits++;
                }
            }
            if (hits > 0) {
                uint32_t a = (base_a * (uint32_t)((hits * 255 + 8) >> 4) + 127u) / 255u;
                blend_at(fb, row + px, sr, sg, sb, a);
            }
        }
    }
}

void fb_stroke_circle(const HomeFb *fb, int cx, int cy, int r, uint32_t abgr)
{
    if (!fb || !fb->base || r <= 1)
        return;
    uint32_t base_a = (abgr >> 24) & 0xFFu;
    if (!base_a)
        return;
    uint32_t sr = abgr & 0xFFu, sg = (abgr >> 8) & 0xFFu, sb = (abgr >> 16) & 0xFFu;
    int ro4 = r * 4;
    int ri4 = (r - 1) * 4 - 2; /* ~1.5px crisp ring */
    if (ri4 < 0) ri4 = 0;
    int ro2 = ro4 * ro4, ri2 = ri4 * ri4;
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= fb->h)
            continue;
        int row = py * fb->stride;
        for (int dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            if (px < 0 || px >= fb->w)
                continue;
            int hits = 0;
            for (int sy = 0; sy < 4; sy++) {
                int qy = dy * 4 + sy - 2;
                int qy2 = qy * qy;
                for (int sx = 0; sx < 4; sx++) {
                    int qx = dx * 4 + sx - 2;
                    int d2 = qx * qx + qy2;
                    if (d2 <= ro2 && d2 >= ri2)
                        hits++;
                }
            }
            if (hits > 0) {
                uint32_t a = (base_a * (uint32_t)((hits * 255 + 8) >> 4) + 127u) / 255u;
                blend_at(fb, row + px, sr, sg, sb, a);
            }
        }
    }
}

void fb_draw_cross(const HomeFb *fb, int cx, int cy, int half, uint32_t abgr)
{
    for (int i = -half; i <= half; i++) {
        fb_put_pixel(fb, cx + i, cy + i, abgr);
        fb_put_pixel(fb, cx + i, cy - i, abgr);
        if (i < half) {
            fb_put_pixel(fb, cx + i + 1, cy + i, fb_with_alpha(abgr, ((abgr >> 24) & 0xFFu) * 3 / 5));
            fb_put_pixel(fb, cx + i, cy + i + 1, fb_with_alpha(abgr, ((abgr >> 24) & 0xFFu) * 3 / 5));
            fb_put_pixel(fb, cx + i + 1, cy - i, fb_with_alpha(abgr, ((abgr >> 24) & 0xFFu) * 3 / 5));
            fb_put_pixel(fb, cx + i, cy - i - 1, fb_with_alpha(abgr, ((abgr >> 24) & 0xFFu) * 3 / 5));
        }
    }
}

void fb_draw_chevron_left(const HomeFb *fb, int cx, int cy, int size, uint32_t abgr)
{
    for (int i = 0; i <= size; i++) {
        fb_put_pixel(fb, cx + i, cy - i, abgr);
        fb_put_pixel(fb, cx + i, cy + i, abgr);
        fb_put_pixel(fb, cx + i + 1, cy - i, abgr);
        fb_put_pixel(fb, cx + i + 1, cy + i, abgr);
    }
}

void fb_draw_chevron_right(const HomeFb *fb, int cx, int cy, int size, uint32_t abgr)
{
    for (int i = 0; i <= size; i++) {
        fb_put_pixel(fb, cx - i, cy - i, abgr);
        fb_put_pixel(fb, cx - i, cy + i, abgr);
        fb_put_pixel(fb, cx - i - 1, cy - i, abgr);
        fb_put_pixel(fb, cx - i - 1, cy + i, abgr);
    }
}

/* Decode one UTF-8 codepoint and advance pointer. */
static uint32_t next_utf8(const char **ps)
{
    const uint8_t *p = (const uint8_t *)*ps;
    uint8_t c = p[0];
    if (c < 0x80u) {
        *ps += 1;
        return c;
    }
    if ((c & 0xE0u) == 0xC0u && (p[1] & 0xC0u) == 0x80u) {
        *ps += 2;
        return ((uint32_t)(c & 0x1Fu) << 6) | (uint32_t)(p[1] & 0x3Fu);
    }
    if ((c & 0xF0u) == 0xE0u && (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u) {
        *ps += 3;
        return ((uint32_t)(c & 0x0Fu) << 12) | ((uint32_t)(p[1] & 0x3Fu) << 6) | (uint32_t)(p[2] & 0x3Fu);
    }
    if ((c & 0xF8u) == 0xF0u && (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u && (p[3] & 0xC0u) == 0x80u) {
        *ps += 4;
        return ((uint32_t)(c & 0x07u) << 18) | ((uint32_t)(p[1] & 0x3Fu) << 12) |
               ((uint32_t)(p[2] & 0x3Fu) << 6) | (uint32_t)(p[3] & 0x3Fu);
    }
    *ps += 1;
    return '?';
}

int fb_text_width(const HomeFont *font, const char *s)
{
    if (!font || !s)
        return 0;
    int w = 0;
    while (*s) {
        uint32_t cp = next_utf8(&s);
        w += font->glyphs[home_font_index(cp)].adv;
    }
    return w;
}

static void draw_glyph(const HomeFb *fb, const HomeFont *font, int x, int y, uint32_t abgr, uint32_t cp)
{
    const HomeGlyph *g = &font->glyphs[home_font_index(cp)];
    if (!g->w || !g->h)
        return;
    uint32_t base_a = (abgr >> 24) & 0xFFu;
    if (!base_a)
        return;
    uint32_t sr = abgr & 0xFFu, sg = (abgr >> 8) & 0xFFu, sb = (abgr >> 16) & 0xFFu;
    const uint8_t *bits = font->bitmap + g->offset;
    int gx = x + g->xoff;
    int gy = y + g->yoff;
    int n = 0;
    for (int row = 0; row < g->h; row++) {
        int py = gy + row;
        if (py < 0 || py >= fb->h) {
            n += g->w;
            continue;
        }
        int frow = py * fb->stride;
        for (int col = 0; col < g->w; col++, n++) {
            uint8_t byte = bits[n >> 1];
            uint32_t nib = (n & 1) ? (byte & 0x0Fu) : (byte >> 4);
            if (!nib)
                continue;
            int px = gx + col;
            if (px < 0 || px >= fb->w)
                continue;
            uint32_t a = (base_a * (nib * 17u) + 127u) / 255u;
            blend_at(fb, frow + px, sr, sg, sb, a);
        }
    }
}

void fb_draw_text(const HomeFb *fb, const HomeFont *font, int x, int y, uint32_t abgr, const char *s)
{
    if (!fb || !fb->base || !font || !s)
        return;
    int cx = x;
    while (*s) {
        uint32_t cp = next_utf8(&s);
        draw_glyph(fb, font, cx, y, abgr, cp);
        cx += font->glyphs[home_font_index(cp)].adv;
    }
}

void fb_draw_text_right(const HomeFb *fb, const HomeFont *font, int right_x, int y, uint32_t abgr, const char *s)
{
    int w = fb_text_width(font, s);
    fb_draw_text(fb, font, right_x - w, y, abgr, s);
}

void fb_draw_text_ellipsis(const HomeFb *fb, const HomeFont *font, int x, int y, int max_w,
                           uint32_t abgr, const char *s)
{
    if (!fb || !fb->base || !font || !s || max_w <= 0)
        return;
    if (fb_text_width(font, s) <= max_w) {
        fb_draw_text(fb, font, x, y, abgr, s);
        return;
    }
    int ell_w = fb_text_width(font, "...");
    int limit = max_w - ell_w;
    int cx = x;
    while (*s) {
        const char *prev = s;
        uint32_t cp = next_utf8(&s);
        int adv = font->glyphs[home_font_index(cp)].adv;
        if (cx - x + adv > limit) {
            (void)prev;
            break;
        }
        draw_glyph(fb, font, cx, y, abgr, cp);
        cx += adv;
    }
    fb_draw_text(fb, font, cx, y, abgr, "...");
}
