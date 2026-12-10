/* psp5 – made by Mille Weber */
#include <math.h>
#include <stdio.h>
#include "popup.h"
#include "look.h"
#include "../theme.h"

#define TEXT_MAIN POPUP_TEXT
#define TEXT_DIM  POPUP_TEXT_DIM

static u32 fade(u32 c, float a)
{
    a = a < 0 ? 0 : a > 1 ? 1 : a;
    return COLOR_ALPHA(c, (int)(((c >> 24) & 0xFF) * a));
}

void popup_dim(float a)
{
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(130 * a)));
}

void popup_panel(float x, float y, float w, float h, u32 color, float a)
{
    const Theme *th = theme_cur();
    u32 bg = th->ink ? th->ink->panel : color;
    u32 br = th->ink ? th->ink->border : RGBA(255, 255, 255, 42);
    gfx_glow(x, y + 2, w, h, 10, RGBA(0, 0, 0, (int)(150 * a)));
    gfx_round_rect(x, y, w, h, 9, fade(br, a));
    gfx_round_rect(x + 1, y + 1, w - 2, h - 2, 8.2f, fade(bg, a));
}

void popup_choice(float x, float y, float w, float h, float a)
{
    popup_choice_tinted(x, y, w, h, RGBA(232, 232, 236, 255), a);
}

void popup_choice_tinted(float x, float y, float w, float h, u32 color, float a)
{
    const Theme *th = theme_cur();
    if (th->ink) {
        theme_sel_box(th, x, y, w, h, 7.0f, fade(RGBA(238, 238, 242, 245), a));
    } else {
        gfx_round_rect(x, y, w, h, 7.0f, fade(color, 0.22f * a));
        gfx_ring(x, y, w, h, 7.0f, fade(color, 0.85f * a));
    }
}

void popup_ask(const char (*lines)[96], int nlines, float line_h, const char *sub, const char *const *labels,
               const u32 *colors, int n, int sel, float a)
{
    if (a <= 0)
        return;
    const Theme *th = theme_cur();
    int has_sub = sub && sub[0];
    float pad = 10;
    float text_h = nlines * line_h + (has_sub ? 28.0f : 20.0f - line_h);
    float w = POPUP_ASK_W, h = pad + text_h + n * POPUP_ITEM + POPUP_EDGE;
    float x = (SCREEN_W - w) / 2, y = 70 + (1 - a) * 10;
    popup_panel(x, y, w, h, POPUP_DARK, a);
    u32 main_fg = THEME_INK(th, text, TEXT_MAIN);
    u32 dim_fg = THEME_INK(th, text_dim, TEXT_DIM);
    for (int l = 0; l < nlines; l++)
        text_draw(x + 12, y + pad + 12 + l * line_h, 0.5f, 0, fade(main_fg, a), ALIGN_LEFT, lines[l]);
    if (has_sub)
        text_draw(x + 12, y + pad + 20 + nlines * line_h, 0.56f, 0, fade(dim_fg, a), ALIGN_LEFT, sub);
    for (int k = 0; k < n; k++) {
        float ry = y + pad + text_h + k * POPUP_ITEM;
        int is_sel = (k == sel);
        if (theme_has_semantic_actions(th) && n == 2) {
            int kind = (k == 0) ? THEME_ACT_CONFIRM : THEME_ACT_NEUTRAL;
            theme_action_box(th, x + POPUP_EDGE, ry, w - 2 * POPUP_EDGE, POPUP_ITEM - 2, 7.0f,
                             kind, is_sel, RGBA(238, 238, 242, 245), 0, a);
            u32 col = theme_action_ink(th, kind, is_sel, th->ink->sel_ink, th->ink->text);
            if (!is_sel)
                col = fade(col, 0.85f);
            text_draw(x + 16, ry + 18, text_fit(0.62f, 0.45f, 0, w - 32, labels[k]), 0, fade(col, a), ALIGN_LEFT, labels[k]);
            continue;
        }
        u32 col = th->ink ? th->ink->text : colors[k];
        if (is_sel) {
            popup_choice_tinted(x + POPUP_EDGE, ry, w - 2 * POPUP_EDGE, POPUP_ITEM - 2, colors[k], a);
            if (th->ink)
                col = th->ink->sel_ink;
        } else {
            col = fade(col, 0.8f);
        }
        text_draw(x + 16, ry + 18, text_fit(0.62f, 0.45f, 0, w - 32, labels[k]), 0, fade(col, a), ALIGN_LEFT, labels[k]);
    }
}

void popup_toast(const char *msg, float a)
{
    const Theme *th = theme_cur();
    float w = 2 * ceilf((text_width(0.62f, 0, msg) + 32) / 2), x = (SCREEN_W - w) / 2, y = 204;
    gfx_glow(x, y, w, 26, 10, RGBA(0, 0, 0, (int)(150 * a)));
    gfx_round_rect(x, y, w, 26, 7, fade(THEME_INK(th, graphite, POPUP_LIGHT), a));
    text_draw(SCREEN_W / 2, y + 17.5f, 0.62f, 0, fade(THEME_INK(th, text_inverse, RGBA(240, 240, 245, 255)), a), ALIGN_CENTER, msg);
}

void popup_progress(const char *title, const char *current, float fraction, int back_button, const char *cancel)
{
    float f = fraction < 0 ? 0 : fraction > 1 ? 1 : fraction;
    float w = 300, h = 96, x = (SCREEN_W - w) / 2, y = 84;
    popup_dim(1);
    popup_panel(x, y, w, h, POPUP_LIGHT, 1);
    text_draw(x + 16, y + 26, 0.66f, 0, TEXT_MAIN, ALIGN_LEFT, title);
    char name[96];
    text_ellipsis(name, sizeof(name), current, 0.5f, w - 32);
    text_draw(x + 16, y + 44, 0.5f, 0, TEXT_DIM, ALIGN_LEFT, name);
    look_bar(x + 16, y + 54, w - 32, 6, f > 0 ? (w - 32) * f : 0, 1); /* as the storage bars: the left end is the bar's, the end of the progress is straight */
    char pct[8];
    snprintf(pct, sizeof(pct), "%d %%", (int)(f * 100));
    text_draw(x + w - 16, y + 26, 0.56f, 0, TEXT_DIM, ALIGN_RIGHT, pct);
    /* the cancel hint: the button's symbol and its name */
    gfx_button(x + 23, y + h - 16, 6.5f, back_button, LOOK_HINT_PLATE, LOOK_HINT_MARK);
    text_draw(x + 34, y + h - 11.5f, 0.54f, 0, TEXT_MAIN, ALIGN_LEFT, cancel);
}
