/* PSP5 REMAKE – Shared config between EBOOT.PBP and psp5_home.prx */
#ifndef HOME_SHARED_H
#define HOME_SHARED_H

#include <stdint.h>
#include <stddef.h>

#define HOME_CFG_MAGIC   0x4D483550u /* "P5HM" */
#define HOME_CFG_VERSION 4u

#define HOME_RGBA(r, g, b, a) \
    ((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(a) << 24))

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t size;
    uint32_t checksum;

    /* Theme palette (0xAABBGGRR, same as PSP GU / gfx.h RGBA) */
    uint32_t panel_top;
    uint32_t panel_bot;
    uint32_t surface_alt;
    uint32_t border;
    uint32_t accent;
    uint32_t text;
    uint32_t text_dim;
    uint32_t sel_fill;
    uint32_t sel_ink;
    uint32_t sel_edge;
    uint32_t ok_col;
    uint32_t warn_col;
    uint32_t err_col;
    uint32_t sym_cross;
    uint32_t sym_circle;

    /* Flags & preferences */
    uint8_t is_light;
    uint8_t confirm_circle;
    uint8_t time_12h;
    uint8_t dst;          /* 0 = -1h, 1 = keep, 2 = +1h */
    uint8_t battery_mode; /* 0 = icon, 1 = percent, 2 = time */
    uint8_t is_launcher;
    uint8_t reserved[2];

    /* Localized Latin-1/UTF-8 labels */
    char lbl_title_fallback[32];
    char lbl_resume[32];
    char lbl_quit[32];
    char lbl_brightness[24];
    char lbl_volume[24];
    char lbl_muted[16];
    char lbl_select[16];
    char lbl_back[16];
} HomeThemeConfig;

static inline uint32_t home_cfg_hash(const HomeThemeConfig *c)
{
    const uint8_t *p = (const uint8_t *)&c->panel_top;
    size_t len = sizeof(*c) - offsetof(HomeThemeConfig, panel_top);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static inline int home_cfg_valid(const HomeThemeConfig *c)
{
    return c && c->magic == HOME_CFG_MAGIC && c->version == HOME_CFG_VERSION &&
           c->size == (uint32_t)sizeof(*c) && c->checksum == home_cfg_hash(c);
}

#endif
