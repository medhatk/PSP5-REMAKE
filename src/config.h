/* psp5 – made by 08Weber */
#ifndef CONFIG_H
#define CONFIG_H

/* psp5:s egna inställningar (ljud, språk, tema) i <data_dir>/psp5.cfg:
 *   sound=1
 *   soundvol=10      (UI click volume: 0 = off, 1..10 = 10%..100%)
 *   bootanim=1       (startskärmen)
 *   lang=auto        (auto, en, sv, de, fr, es, it, nl, pt, ru, ja)
 *   theme=ps5        (se theme.c)
 *   themeart=1       (spelens bilder bakom korten)
 *   hidedupes=1      (samma spel-ID och titel två gånger: visa bara det första)
 *   allgames=0       (Spel-raden: 0 = fästa + senast spelade, 1 = alla spel, issue #30)
 *   battery=0      (bredvid batteriet: 0 = inget, 1 = procent, 2 = tid kvar)
 *   charge_fx=1    (charging halo animation and chime when charger connects)
 *   previews=0       (spelets video ICON1.PMF och musik SND0.AT3 på valt kort, som i XMB)
 *   shuffle=0        (musiken spelar låtarna i slumpad ordning)
 *   screenoff=0      (skärmen släcks efter 0 = aldrig, 1/2/3/4 = 1/3/5/10 min utan knapptryck)
 *   autosleep=0      (viloläge efter 0 = aldrig, 1/2/3/4 = 5/10/15/30 min – inte medan musik spelar)
 *   autostandby=0    (Standby Screen efter 0 = aldrig, 1/2/3 = 1/3/5 min utan knapptryck)
 *   slider_standby=1 (PSP Go: enter Standby Screen when the display slider is closed)
 *   control_center=1 (HOME öppnar psp5:s Control Center i stället för systemets/Custom Home)
 *   dst=1            (Date and Time, Daylight Saving: 0 = -1h, 1 = keep, 2 = +1h; datetime.h)
 *   datefmt=0        (0 = YYYY.MM.DD, 1 = MM.DD.YYYY, 2 = DD.MM.YYYY)
 *   timefmt=0        (0 = 24-hour clock, 1 = 12-hour clock)
 *   tab_apps=1       (top bar: show Apps tab)
 *   tab_library=1    (top bar: show Library tab and trailing Library card)
 *   tab_media=1      (top bar: show Media tab)
 *   media_music=1    (Media tab: show Music card)
 *   media_pictures=1 (Media tab: show Pictures card)
 *   media_videos=1   (Media tab: show Videos card)
 *   launch_confirm=1 (show confirmation dialog before launching games/apps)
 *   reduce_motion=0  (skip/speed up UI slide and scroll animations)
 *   backdrop_fx=3    (calm backdrop effects: 0 = off, 1 = waves, 2 = watermark, 3 = all)
 *   btn_triangle=0   (Triangle shortcut: 0 = Search, 1 = Settings, 2 = Off)
 *   btn_start=0      (START shortcut: 0 = Quick Settings, 1 = Launch, 2 = Off)
 *   btn_select=0     (SELECT shortcut: 0 = Categories, 1 = Music)
 *   wallpaper=       (egen bakgrundsbild, t.ex. ms0:/PICTURE/bild.jpg – tom = temats) */
extern unsigned char g_shuffle;
extern unsigned char g_screen_off;
extern unsigned char g_auto_sleep;
extern unsigned char g_auto_standby;
extern unsigned char g_slider_standby;
extern unsigned char g_boot_anim;
extern unsigned char g_control_center;
extern unsigned char g_hide_dupes;
extern unsigned char g_all_games;
extern unsigned char g_battery;
extern unsigned char g_charge_fx;
extern unsigned char g_previews;
extern unsigned char g_tab_apps;
extern unsigned char g_tab_library;
extern unsigned char g_tab_media;
extern unsigned char g_media_music;
extern unsigned char g_media_pictures;
extern unsigned char g_media_videos;
extern unsigned char g_launch_confirm;
extern unsigned char g_reduce_motion;
extern unsigned char g_backdrop_fx;
extern unsigned char g_btn_triangle;
extern unsigned char g_btn_start;
extern unsigned char g_btn_select;
extern unsigned char g_ingame_home;
extern char g_wallpaper[192];

void config_load(const char *data_dir);
void config_save(const char *data_dir);
int config_has_cc_shortcut(unsigned char control_center, unsigned char btn_triangle);
void config_reset_shortcuts(const char *data_dir);

#endif
