/* psp5 – made by 08Weber */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "sound.h"
#include "lang.h"
#include "theme.h"
#include "datetime.h"

unsigned char g_boot_anim = 1;
unsigned char g_control_center = 1;
unsigned char g_hide_dupes = 1;
unsigned char g_all_games;
unsigned char g_battery;
unsigned char g_charge_fx = 1;
unsigned char g_previews;
unsigned char g_shuffle;
unsigned char g_screen_off;
unsigned char g_auto_sleep;
unsigned char g_auto_standby;
unsigned char g_slider_standby = 1;
unsigned char g_tab_apps = 1;
unsigned char g_tab_library = 1;
unsigned char g_tab_media = 1;
unsigned char g_media_music = 1;
unsigned char g_media_pictures = 1;
unsigned char g_media_videos = 1;
unsigned char g_launch_confirm = 1;
unsigned char g_reduce_motion;
unsigned char g_backdrop_fx = 3;
unsigned char g_btn_triangle; /* 0 = Search (default), 1 = Settings, 2 = Off */
unsigned char g_btn_start;    /* 0 = Quick Settings (default), 1 = Launch, 2 = Off */
unsigned char g_btn_select;   /* 0 = Categories (default), 1 = Music */
unsigned char g_ingame_home;  /* 1 = psp5_home.prx enabled in PLUGINS.TXT (synced at runtime) */
char g_wallpaper[192];

int config_has_cc_shortcut(unsigned char control_center, unsigned char btn_triangle)
{
    return control_center != 0 || btn_triangle == 1;
}

void config_reset_shortcuts(const char *data_dir)
{
    g_control_center = 1;
    g_btn_triangle = 0;
    g_btn_start = 0;
    g_btn_select = 0;
    config_save(data_dir);
}

void config_load(const char *data_dir)
{
    char path[200], buf[1024] = "";
    snprintf(path, sizeof(path), "%s/psp5.cfg", data_dir);
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd >= 0) {
        int n = sceIoRead(fd, buf, sizeof(buf) - 1);
        sceIoClose(fd);
        buf[n > 0 ? n : 0] = 0;
        const char *p;
        int legacy_sound_off = 0;
        if ((p = strstr(buf, "sound=")))
            legacy_sound_off = p[6] == '0';
        if ((p = strstr(buf, "soundvol="))) {
            int v = atoi(p + 9);
            g_sound_vol = v < 0 ? 0 : v > 10 ? 10 : v;
        }
        if (legacy_sound_off)
            g_sound_vol = 0;
        g_sound_on = 1;
        if ((p = strstr(buf, "bootanim=")))
            g_boot_anim = p[9] != '0';
        if ((p = strstr(buf, "lang=")))
            g_lang_setting = lang_from_code(p + 5);
        if ((p = strstr(buf, "theme=")))
            g_theme = theme_from_code(p + 6);
        if ((p = strstr(buf, "themeart=")))
            g_theme_art = p[9] != '0';
        if ((p = strstr(buf, "hidedupes=")))
            g_hide_dupes = p[10] != '0';
        if ((p = strstr(buf, "allgames=")))
            g_all_games = p[9] != '0';
        if ((p = strstr(buf, "battery=")) && p[8] >= '0' && p[8] <= '2')
            g_battery = p[8] - '0';
        if ((p = strstr(buf, "charge_fx=")))
            g_charge_fx = p[10] != '0';
        if ((p = strstr(buf, "previews=")))
            g_previews = p[9] != '0';
        if ((p = strstr(buf, "shuffle=")))
            g_shuffle = p[8] != '0';
        if ((p = strstr(buf, "screenoff=")) && p[10] >= '0' && p[10] <= '4')
            g_screen_off = p[10] - '0';
        if ((p = strstr(buf, "autosleep=")) && p[10] >= '0' && p[10] <= '4')
            g_auto_sleep = p[10] - '0';
        if ((p = strstr(buf, "autostandby=")) && p[12] >= '0' && p[12] <= '3')
            g_auto_standby = p[12] - '0';
        if ((p = strstr(buf, "slider_standby=")))
            g_slider_standby = p[15] != '0';
        g_control_center = 1;
        if ((p = strstr(buf, "dst=")) && p[4] >= '0' && p[4] <= '2')
            g_dt_dst = p[4] - '0';
        if ((p = strstr(buf, "datefmt=")) && p[8] >= '0' && p[8] <= '2')
            g_dt_date = p[8] - '0';
        if ((p = strstr(buf, "timefmt=")) && p[8] >= '0' && p[8] <= '1')
            g_dt_time = p[8] - '0';
        if ((p = strstr(buf, "tab_apps=")))
            g_tab_apps = p[9] != '0';
        if ((p = strstr(buf, "tab_library=")))
            g_tab_library = p[12] != '0';
        if ((p = strstr(buf, "tab_media=")))
            g_tab_media = p[10] != '0';
        if ((p = strstr(buf, "media_music=")))
            g_media_music = p[12] != '0';
        if ((p = strstr(buf, "media_pictures=")))
            g_media_pictures = p[15] != '0';
        if ((p = strstr(buf, "media_videos=")))
            g_media_videos = p[13] != '0';
        if (!g_media_music && !g_media_pictures && !g_media_videos)
            g_media_music = 1;
        if ((p = strstr(buf, "launch_confirm=")))
            g_launch_confirm = p[15] != '0';
        if ((p = strstr(buf, "reduce_motion=")))
            g_reduce_motion = p[14] != '0';
        if ((p = strstr(buf, "backdrop_fx=")) && p[12] >= '0' && p[12] <= '3')
            g_backdrop_fx = p[12] - '0';
        if ((p = strstr(buf, "btn_triangle=")) && p[13] >= '0' && p[13] <= '2')
            g_btn_triangle = p[13] - '0';
        if ((p = strstr(buf, "btn_start=")) && p[10] >= '0' && p[10] <= '2')
            g_btn_start = p[10] - '0';
        if ((p = strstr(buf, "btn_select=")) && p[11] >= '0' && p[11] <= '1')
            g_btn_select = p[11] - '0';
        if ((p = strstr(buf, "wallpaper="))) {
            p += 10;
            int len = strcspn(p, "\r\n");
            snprintf(g_wallpaper, sizeof(g_wallpaper), "%.*s", len, p);
        }
    }
    lang_apply();
    if (!config_has_cc_shortcut(g_control_center, g_btn_triangle)) {
        g_control_center = 1;
        config_save(data_dir);
    }
}

void config_save(const char *data_dir)
{
    if (!config_has_cc_shortcut(g_control_center, g_btn_triangle))
        g_control_center = 1;
    char path[200], buf[1024];
    snprintf(path, sizeof(path), "%s/psp5.cfg", data_dir);
    int n = snprintf(buf, sizeof(buf),
                     "sound=%d\nsoundvol=%d\nbootanim=%d\nlang=%s\ntheme=%s\nthemeart=%d\nhidedupes=%d\nallgames=%d\nbattery=%d\n"
                     "previews=%d\nshuffle=%d\nscreenoff=%d\nautosleep=%d\nautostandby=%d\nslider_standby=%d\ncontrol_center=%d\ndst=%d\ndatefmt=%d\ntimefmt=%d\n"
                     "tab_apps=%d\ntab_library=%d\ntab_media=%d\nmedia_music=%d\nmedia_pictures=%d\nmedia_videos=%d\n"
                     "launch_confirm=%d\nreduce_motion=%d\nbackdrop_fx=%d\nbtn_triangle=%d\nbtn_start=%d\nbtn_select=%d\ncharge_fx=%d\nwallpaper=%s\n",
                     g_sound_on ? 1 : 0, g_sound_vol <= 10 ? g_sound_vol : 10, g_boot_anim ? 1 : 0, lang_code(g_lang_setting), theme_cur()->code,
                     g_theme_art ? 1 : 0, g_hide_dupes ? 1 : 0, g_all_games ? 1 : 0, g_battery, g_previews ? 1 : 0,
                     g_shuffle ? 1 : 0, g_screen_off, g_auto_sleep, g_auto_standby <= 3 ? g_auto_standby : 0, g_slider_standby ? 1 : 0, g_control_center ? 1 : 0,
                     g_dt_dst <= DT_DST_ADD ? g_dt_dst : DT_DST_KEEP,
                     g_dt_date <= DT_DATE_DMY ? g_dt_date : DT_DATE_YMD,
                     g_dt_time <= DT_TIME_12 ? g_dt_time : DT_TIME_24,
                     g_tab_apps ? 1 : 0, g_tab_library ? 1 : 0, g_tab_media ? 1 : 0,
                     g_media_music ? 1 : 0, g_media_pictures ? 1 : 0, g_media_videos ? 1 : 0,
                     g_launch_confirm ? 1 : 0, g_reduce_motion ? 1 : 0,
                     g_backdrop_fx <= 3 ? g_backdrop_fx : 3,
                     g_btn_triangle <= 2 ? g_btn_triangle : 0,
                     g_btn_start <= 2 ? g_btn_start : 0,
                     g_btn_select <= 1 ? g_btn_select : 0,
                     g_charge_fx ? 1 : 0,
                     g_wallpaper);
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, buf, n);
        sceIoClose(fd);
    }
}
