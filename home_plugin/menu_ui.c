/* PSP5 REMAKE – Platform-independent themed in-game HOME menu renderer & state */
#include <string.h>
#include "menu_ui.h"

/* Balanced 16:9 modal card (320 x 180 with 3 rows) centered on PSP's 480x272 display */
#define CARD_W       320
#define CARD_R       11
#define HEADER_H     44
#define LIST_PAD_TOP 10
#define LIST_PAD_BOT 10
#define ROW_PITCH    26
#define PILL_H       24
#define PILL_R       7
#define GROUP_GAP    10
#define FOOTER_H     26

static void copy_str(char *dst, size_t dst_sz, const char *src)
{
    if (!dst || dst_sz == 0)
        return;
    if (!src) {
        dst[0] = 0;
        return;
    }
    size_t i = 0;
    while (i + 1 < dst_sz && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static char *append_str(char *p, char *end, const char *s)
{
    if (!s)
        return p;
    while (p < end && *s)
        *p++ = *s++;
    *p = 0;
    return p;
}

static char *append_uint(char *p, char *end, unsigned int v, int min_digits)
{
    char tmp[16];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v > 0 && n < 15);
    while (n < min_digits && n < 15)
        tmp[n++] = '0';
    while (n > 0 && p < end)
        *p++ = tmp[--n];
    *p = 0;
    return p;
}

void home_menu_default_cfg(HomeThemeConfig *c)
{
    memset(c, 0, sizeof(*c));
    c->magic = HOME_CFG_MAGIC;
    c->version = HOME_CFG_VERSION;
    c->size = (uint32_t)sizeof(*c);

    /* Default PS5 dark theme matching src/theme.c & src/ui.c cc_colors() */
    c->panel_top   = HOME_RGBA(36, 35, 39, 255);
    c->panel_bot   = HOME_RGBA(19, 20, 26, 255);
    c->surface_alt = HOME_RGBA(48, 52, 62, 255);
    c->border      = HOME_RGBA(78, 86, 102, 255);
    c->accent      = HOME_RGBA(56, 130, 246, 255);
    c->text        = HOME_RGBA(240, 240, 245, 255);
    c->text_dim    = HOME_RGBA(162, 170, 186, 255);
    c->sel_fill    = HOME_RGBA(236, 236, 240, 255);
    c->sel_ink     = HOME_RGBA(18, 22, 30, 255);
    c->sel_edge    = 0;
    c->ok_col      = HOME_RGBA(78, 198, 128, 255);
    c->warn_col    = HOME_RGBA(240, 184, 92, 255);
    c->err_col     = HOME_RGBA(232, 92, 86, 255);
    c->sym_cross   = 0;
    c->sym_circle  = 0;

    c->is_light       = 0;
    c->confirm_circle = 0;
    c->time_12h       = 0;
    c->dst            = 1;
    c->battery_mode   = 1;
    c->is_launcher    = 1;

    copy_str(c->lbl_title_fallback, sizeof(c->lbl_title_fallback), "PSP5 Game Menu");
    copy_str(c->lbl_resume, sizeof(c->lbl_resume), "Resume Game");
    copy_str(c->lbl_quit, sizeof(c->lbl_quit), "Exit to PSP5");
    copy_str(c->lbl_brightness, sizeof(c->lbl_brightness), "Brightness");
    copy_str(c->lbl_volume, sizeof(c->lbl_volume), "Volume");
    copy_str(c->lbl_muted, sizeof(c->lbl_muted), "Muted");
    copy_str(c->lbl_select, sizeof(c->lbl_select), "Select");
    copy_str(c->lbl_back, sizeof(c->lbl_back), "Back");

    c->checksum = home_cfg_hash(c);
}

static int item_group(HomeMenuItemId id)
{
    return (id == HM_ITEM_BRIGHTNESS || id == HM_ITEM_VOLUME) ? 1 : 0;
}

void home_menu_build(HomeMenuState *st)
{
    int n = 0;
    st->items[n++] = HM_ITEM_RESUME;
    st->items[n++] = HM_ITEM_QUIT;
    if (st->has_brightness)
        st->items[n++] = HM_ITEM_BRIGHTNESS;
    if (st->has_volume)
        st->items[n++] = HM_ITEM_VOLUME;
    st->item_count = n;
    if (st->sel < 0 || st->sel >= n)
        st->sel = 0;

    int gaps = 0;
    for (int i = 1; i < n; i++) {
        if (item_group(st->items[i]) != item_group(st->items[i - 1]))
            gaps++;
    }

    int list_h = LIST_PAD_TOP + n * ROW_PITCH + gaps * GROUP_GAP + LIST_PAD_BOT;
    st->card_w = CARD_W;
    st->card_h = HEADER_H + 1 + list_h + 1 + FOOTER_H;
    st->card_x = (HOME_FB_W - st->card_w) / 2;
    st->card_y = (HOME_FB_H - st->card_h) / 2;
}

static void draw_button_glyph(const HomeFb *fb, int cx, int cy, int is_circle,
                              const HomeThemeConfig *cfg)
{
    uint32_t plate = cfg->is_light ? HOME_RGBA(41, 41, 41, 255) : HOME_RGBA(236, 236, 240, 255);
    uint32_t mark  = cfg->is_light ? HOME_RGBA(241, 240, 234, 255) : HOME_RGBA(18, 22, 30, 255);
    uint32_t sym   = is_circle ? cfg->sym_circle : cfg->sym_cross;

    if (sym) {
        plate = cfg->is_light ? HOME_RGBA(222, 221, 215, 255) : cfg->surface_alt;
        mark  = sym;
        fb_fill_circle(fb, cx, cy, 6, plate);
        fb_stroke_circle(fb, cx, cy, 6, fb_with_alpha(cfg->border, 220));
    } else {
        fb_fill_circle(fb, cx, cy, 6, plate);
    }

    if (is_circle)
        fb_stroke_circle(fb, cx, cy, 3, mark);
    else
        fb_draw_cross(fb, cx, cy, 2, mark);
}

static void draw_battery(const HomeFb *fb, int right_x, int cy, const HomeMenuState *st)
{
    const HomeThemeConfig *cfg = &st->cfg;
    if (!st->bat_present)
        return;

    int pct = st->bat_pct;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    char txt[20];
    txt[0] = 0;
    if (cfg->battery_mode == 1 && st->bat_pct >= 0) {
        char *p = append_uint(txt, txt + sizeof(txt) - 1, (unsigned int)pct, 1);
        append_str(p, txt + sizeof(txt) - 1, "%");
    } else if (cfg->battery_mode == 2 && st->bat_mins > 0) {
        int h = st->bat_mins / 60;
        int m = st->bat_mins % 60;
        char *p = txt;
        if (h > 0) {
            p = append_uint(p, txt + sizeof(txt) - 1, (unsigned int)h, 1);
            p = append_str(p, txt + sizeof(txt) - 1, "h ");
        }
        p = append_uint(p, txt + sizeof(txt) - 1, (unsigned int)m, 1);
        append_str(p, txt + sizeof(txt) - 1, "m");
    } else if (st->bat_pct >= 0 && cfg->battery_mode != 0) {
        char *p = append_uint(txt, txt + sizeof(txt) - 1, (unsigned int)pct, 1);
        append_str(p, txt + sizeof(txt) - 1, "%");
    }

    int text_w = txt[0] ? fb_text_width(&HOME_FONT_SM, txt) : 0;
    int bx = right_x - text_w - (text_w ? 6 : 0) - 20;
    int by = cy - 4;

    uint32_t frame_col = cfg->text_dim;
    uint32_t fill_col = cfg->text;
    if (st->bat_charging) {
        fill_col = cfg->ok_col;
        frame_col = cfg->ok_col;
    } else if (st->bat_pct >= 0 && pct <= 15) {
        fill_col = cfg->err_col;
        frame_col = cfg->err_col;
    } else if (st->bat_pct >= 0 && pct <= 30) {
        fill_col = cfg->warn_col;
    }

    fb_stroke_round_rect(fb, bx, by, 18, 9, 2, frame_col);
    fb_fill_rect(fb, bx + 18, by + 2, 2, 5, frame_col);

    int max_fw = 14;
    int fw = (pct * max_fw + 50) / 100;
    if (pct > 0 && fw < 1)
        fw = 1;
    if (fw > 0)
        fb_fill_rect(fb, bx + 2, by + 2, fw, 5, fill_col);

    if (txt[0]) {
        uint32_t tcol = st->bat_charging ? cfg->ok_col : (pct <= 15 && st->bat_pct >= 0 ? cfg->err_col : cfg->text_dim);
        fb_draw_text_right(fb, &HOME_FONT_SM, right_x, cy - (HOME_FONT_SM.ascent / 2) - 1, tcol, txt);
    }
}

static void format_clock(char *out, size_t sz, int hour, int minute, int time_12h)
{
    char *p = out;
    char *end = out + sz - 1;
    int h = hour;
    const char *suf = "";
    if (time_12h) {
        suf = (h >= 12) ? " PM" : " AM";
        h %= 12;
        if (h == 0)
            h = 12;
        p = append_uint(p, end, (unsigned int)h, 1);
    } else {
        p = append_uint(p, end, (unsigned int)h, 2);
    }
    p = append_str(p, end, ":");
    p = append_uint(p, end, (unsigned int)minute, 2);
    append_str(p, end, suf);
}

void home_menu_draw_backdrop(const HomeFb *fb, const HomeMenuState *st)
{
    uint32_t scrim = st->cfg.is_light ? HOME_RGBA(12, 12, 14, 255) : HOME_RGBA(4, 6, 10, 255);
    fb_dim_fullscreen(fb, scrim, 158);
    fb_draw_shadow(fb, st->card_x, st->card_y, st->card_w, st->card_h, CARD_R, 7, 130);
}

static const char *item_label(const HomeThemeConfig *c, HomeMenuItemId id)
{
    switch (id) {
    case HM_ITEM_RESUME:     return c->lbl_resume;
    case HM_ITEM_QUIT:       return c->lbl_quit;
    case HM_ITEM_BRIGHTNESS: return c->lbl_brightness;
    case HM_ITEM_VOLUME:     return c->lbl_volume;
    default:                 return "";
    }
}

static void draw_slider(const HomeFb *fb, int right_x, int cy, int val, int max_val,
                        int selected, const HomeThemeConfig *cfg, uint32_t text_col,
                        const char *val_text)
{
    const int val_col_w = 50;
    int val_y = cy - (HOME_FONT_SM.ascent / 2) - 1;
    int tw = fb_text_width(&HOME_FONT_SM, val_text);

    if (selected) {
        fb_draw_chevron_right(fb, right_x - 1, cy, 3, text_col);
        int text_right = right_x - 10;
        fb_draw_text_right(fb, &HOME_FONT_SM, text_right, val_y, text_col, val_text);
        int left_x = text_right - tw - 10;
        if (left_x < right_x - val_col_w)
            left_x = right_x - val_col_w;
        fb_draw_chevron_left(fb, left_x, cy, 3, text_col);
    } else {
        fb_draw_text_right(fb, &HOME_FONT_SM, right_x - 2, val_y, text_col, val_text);
    }

    int bar_w = 82;
    int bar_h = 4;
    int bx = right_x - val_col_w - 8 - bar_w;
    int by = cy - 2;

    uint32_t track_col = selected
        ? fb_with_alpha(text_col, 62)
        : (cfg->is_light ? fb_with_alpha(cfg->border, 190) : fb_with_alpha(cfg->surface_alt, 220));
    uint32_t fill_col = selected ? text_col : cfg->accent;

    fb_fill_round_rect(fb, bx, by, bar_w, bar_h, 2, track_col, track_col);
    if (max_val > 0 && val > 0) {
        int fw = (val * bar_w + max_val / 2) / max_val;
        if (fw < 4) fw = 4;
        if (fw > bar_w) fw = bar_w;
        fb_fill_round_rect(fb, bx, by, fw, bar_h, 2, fill_col, fill_col);
    }
}

void home_menu_draw_card(const HomeFb *fb, const HomeMenuState *st)
{
    const HomeThemeConfig *cfg = &st->cfg;
    int x = st->card_x;
    int y = st->card_y;
    int w = st->card_w;
    int h = st->card_h;

    /* Main opaque rounded card with theme vertical gradient & crisp border */
    fb_fill_round_rect(fb, x, y, w, h, CARD_R, cfg->panel_top, cfg->panel_bot);
    fb_stroke_round_rect(fb, x, y, w, h, CARD_R, fb_with_alpha(cfg->border, 225));

    /* Subtle top accent pill centered along top edge */
    int acc_w = 44;
    fb_fill_round_rect(fb, x + (w - acc_w) / 2, y + 4, acc_w, 2, 1,
                       fb_with_alpha(cfg->accent, 210), fb_with_alpha(cfg->accent, 210));

    /* --- Header --- */
    int pad_x = 16;
    int right_x = x + w - pad_x;

    char clk[16];
    format_clock(clk, sizeof(clk), st->hour, st->minute, cfg->time_12h);
    int clk_w = fb_text_width(&HOME_FONT_SM, clk);

    int title_max_w = w - pad_x * 2 - clk_w - 18;
    if (title_max_w < 80)
        title_max_w = 80;
    const char *title = st->game_title[0] ? st->game_title : cfg->lbl_title_fallback;
    fb_draw_text_ellipsis(fb, &HOME_FONT_MD, x + pad_x, y + 10, title_max_w, cfg->text, title);

    /* Subtitle: DISC_ID (if available) or clean "PSP5" label — never theme name */
    const char *sub = st->game_id[0] ? st->game_id : "PSP5";
    int sub_max_w = w - pad_x * 2 - 74;
    if (sub_max_w < 60)
        sub_max_w = 60;
    fb_draw_text_ellipsis(fb, &HOME_FONT_SM, x + pad_x, y + 26, sub_max_w, cfg->text_dim, sub);

    /* Clock (top right) & Battery (bottom right of header) */
    fb_draw_text_right(fb, &HOME_FONT_SM, right_x, y + 11, cfg->text, clk);
    draw_battery(fb, right_x, y + 31, st);

    /* Header divider */
    uint32_t div_col = fb_with_alpha(cfg->border, cfg->is_light ? 165 : 115);
    fb_fill_rect(fb, x + 14, y + HEADER_H, w - 28, 1, div_col);

    /* --- Action rows --- */
    int ry = y + HEADER_H + 1 + LIST_PAD_TOP;
    int row_x = x + 12;
    int row_w = w - 24;

    for (int i = 0; i < st->item_count; i++) {
        if (i > 0 && item_group(st->items[i]) != item_group(st->items[i - 1])) {
            fb_fill_rect(fb, x + 18, ry + (GROUP_GAP / 2) - 1, w - 36, 1,
                         fb_with_alpha(cfg->border, cfg->is_light ? 130 : 80));
            ry += GROUP_GAP;
        }

        HomeMenuItemId id = st->items[i];
        int selected = (i == st->sel);

        uint32_t fg = cfg->text;
        uint32_t sub_fg = cfg->text_dim;

        if (selected) {
            fg = cfg->sel_ink;
            sub_fg = fg;
            fb_fill_round_rect(fb, row_x, ry, row_w, PILL_H, PILL_R, cfg->sel_fill, cfg->sel_fill);
            if (cfg->sel_edge)
                fb_stroke_round_rect(fb, row_x, ry, row_w, PILL_H, PILL_R, cfg->sel_edge);
        }

        int text_y = ry + (PILL_H - HOME_FONT_MD.ascent) / 2 - 2;
        int label_x = row_x + 12;

        if (id == HM_ITEM_BRIGHTNESS) {
            int bmax = st->brightness_max > 0 ? st->brightness_max : 3;
            int bdisp = st->brightness + 1;
            int bmax_disp = bmax + 1;
            char vtxt[16];
            char *vp = append_uint(vtxt, vtxt + sizeof(vtxt) - 1, (unsigned int)bdisp, 1);
            vp = append_str(vp, vtxt + sizeof(vtxt) - 1, "/");
            append_uint(vp, vtxt + sizeof(vtxt) - 1, (unsigned int)bmax_disp, 1);

            fb_draw_text_ellipsis(fb, &HOME_FONT_MD, label_x, text_y, 118, fg, item_label(cfg, id));
            draw_slider(fb, row_x + row_w - 10, ry + PILL_H / 2,
                        st->brightness + 1, bmax_disp, selected, cfg, sub_fg, vtxt);
        } else if (id == HM_ITEM_VOLUME) {
            int vol = st->volume;
            if (vol < 0) vol = 0;
            if (vol > 30) vol = 30;
            char vtxt[16];
            char *vp = append_uint(vtxt, vtxt + sizeof(vtxt) - 1, (unsigned int)vol, 1);
            vp = append_str(vp, vtxt + sizeof(vtxt) - 1, "/30");
            const char *disp = vtxt;
            if (st->vol_muted && cfg->lbl_muted[0] &&
                fb_text_width(&HOME_FONT_SM, cfg->lbl_muted) <= 34) {
                disp = cfg->lbl_muted;
            }

            fb_draw_text_ellipsis(fb, &HOME_FONT_MD, label_x, text_y, 118, fg, item_label(cfg, id));
            draw_slider(fb, row_x + row_w - 10, ry + PILL_H / 2,
                        st->vol_muted ? 0 : vol, 30, selected, cfg, sub_fg, disp);
        } else {
            fb_draw_text_ellipsis(fb, &HOME_FONT_MD, label_x, text_y, row_w - 24, fg, item_label(cfg, id));
        }

        ry += ROW_PITCH;
    }

    /* --- Footer --- */
    int fy_div = y + h - FOOTER_H - 1;
    fb_fill_rect(fb, x + 14, fy_div, w - 28, 1, div_col);

    int fcy = fy_div + 1 + FOOTER_H / 2;
    int ft_y = fcy - HOME_FONT_SM.ascent / 2 - 1;

    fb_draw_text(fb, &HOME_FONT_SM, x + pad_x, ft_y, cfg->text_dim, "HOME");

    HomeMenuItemId cur_id = st->items[st->sel];
    int show_lr = (cur_id == HM_ITEM_BRIGHTNESS || cur_id == HM_ITEM_VOLUME);

    int back_w = fb_text_width(&HOME_FONT_SM, cfg->lbl_back);
    int sel_w  = fb_text_width(&HOME_FONT_SM, cfg->lbl_select);

    int cx_r = right_x;
    fb_draw_text_right(fb, &HOME_FONT_SM, cx_r, ft_y, cfg->text, cfg->lbl_back);
    cx_r -= back_w + 5;
    draw_button_glyph(fb, cx_r - 6, fcy, cfg->confirm_circle ? 0 : 1, cfg);
    cx_r -= 22;

    if (!show_lr) {
        fb_draw_text_right(fb, &HOME_FONT_SM, cx_r, ft_y, cfg->text, cfg->lbl_select);
        cx_r -= sel_w + 5;
        draw_button_glyph(fb, cx_r - 6, fcy, cfg->confirm_circle ? 1 : 0, cfg);
    } else {
        fb_draw_chevron_right(fb, cx_r - 1, fcy, 3, cfg->text);
        fb_draw_chevron_left(fb, cx_r - 15, fcy, 3, cfg->text);
    }
}

HomeMenuAction home_menu_on_up(HomeMenuState *st)
{
    if (st->item_count <= 0)
        return HM_ACT_NONE;
    st->sel = (st->sel - 1 + st->item_count) % st->item_count;
    return HM_ACT_NONE;
}

HomeMenuAction home_menu_on_down(HomeMenuState *st)
{
    if (st->item_count <= 0)
        return HM_ACT_NONE;
    st->sel = (st->sel + 1) % st->item_count;
    return HM_ACT_NONE;
}

HomeMenuAction home_menu_on_lr(HomeMenuState *st, int dir, int *out_delta)
{
    if (st->item_count <= 0 || dir == 0)
        return HM_ACT_NONE;
    if (st->items[st->sel] == HM_ITEM_BRIGHTNESS) {
        if (out_delta)
            *out_delta = dir > 0 ? 1 : -1;
        return HM_ACT_BRIGHT_DELTA;
    }
    if (st->items[st->sel] == HM_ITEM_VOLUME) {
        if (out_delta)
            *out_delta = dir > 0 ? 1 : -1;
        return HM_ACT_VOL_DELTA;
    }
    return HM_ACT_NONE;
}

HomeMenuAction home_menu_on_confirm(HomeMenuState *st)
{
    if (st->item_count <= 0)
        return HM_ACT_NONE;
    switch (st->items[st->sel]) {
    case HM_ITEM_RESUME: return HM_ACT_RESUME;
    case HM_ITEM_QUIT:   return HM_ACT_QUIT;
    default:             return HM_ACT_NONE;
    }
}

HomeMenuAction home_menu_on_cancel(HomeMenuState *st)
{
    (void)st;
    return HM_ACT_RESUME;
}
