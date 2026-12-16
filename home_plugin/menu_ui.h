/* PSP5 REMAKE – Platform-independent themed in-game HOME menu renderer & state */
#ifndef HOME_MENU_UI_H
#define HOME_MENU_UI_H

#include <stdint.h>
#include "home_shared.h"
#include "fb.h"

typedef enum {
    HM_ITEM_RESUME = 0,
    HM_ITEM_QUIT,
    HM_ITEM_BRIGHTNESS,
    HM_ITEM_VOLUME,
    HM_ITEM_MAX
} HomeMenuItemId;

typedef enum {
    HM_ACT_NONE = 0,
    HM_ACT_RESUME,
    HM_ACT_QUIT,
    HM_ACT_BRIGHT_DELTA,
    HM_ACT_VOL_DELTA
} HomeMenuAction;

typedef struct {
    HomeThemeConfig cfg;

    char game_title[64];
    char game_id[20];

    int has_brightness;
    int brightness;     /* 0..3 (or higher if custom level) */
    int brightness_max; /* usually 3 (displays as 1..4) */

    int has_volume;
    int volume;         /* 0..30 (PSP_IMPOSE_MAIN_VOLUME) */
    int vol_muted;      /* 1 if muted before menu opened (cleared when adjusted) */

    int bat_present;
    int bat_pct;        /* 0..100 or -1 */
    int bat_charging;   /* 0/1 */
    int bat_mins;       /* minutes remaining or -1 */

    int hour;           /* 0..23 (local, after DST) */
    int minute;         /* 0..59 */

    /* Built item list */
    HomeMenuItemId items[HM_ITEM_MAX];
    int item_count;
    int sel;

    /* Computed card geometry (updated on layout) */
    int card_x, card_y, card_w, card_h;
} HomeMenuState;

void home_menu_default_cfg(HomeThemeConfig *cfg);
void home_menu_build(HomeMenuState *st);

/* Draws dimmed backdrop + card exterior shadow ONCE when menu opens. */
void home_menu_draw_backdrop(const HomeFb *fb, const HomeMenuState *st);

/* Redraws the opaque themed modal card cleanly (safe to call repeatedly on input/clock updates). */
void home_menu_draw_card(const HomeFb *fb, const HomeMenuState *st);

/* Pure input handlers returning HM_ACT_* (and optional *out_delta = -1/+1). */
HomeMenuAction home_menu_on_up(HomeMenuState *st);
HomeMenuAction home_menu_on_down(HomeMenuState *st);
HomeMenuAction home_menu_on_lr(HomeMenuState *st, int dir, int *out_delta);
HomeMenuAction home_menu_on_confirm(HomeMenuState *st);
HomeMenuAction home_menu_on_cancel(HomeMenuState *st);

#endif
