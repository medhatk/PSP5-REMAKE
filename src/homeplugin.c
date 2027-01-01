/* PSP5 REMAKE – Manager for the companion psp5_home.prx in-game HOME menu plugin */
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include "homeplugin.h"
#include "home_prx_data.h"
#include "../home_plugin/home_shared.h"
#include "config.h"
#include "datetime.h"
#include "lang.h"
#include "plugins.h"
#include "system.h"
#include "theme.h"

static u32 s_last_cfg_hash;
static int s_has_cfg_hash;

static u32 mix_rgba(u32 a, u32 b, float t)
{
    int r0 = (int)(a & 0xFF), g0 = (int)((a >> 8) & 0xFF), b0 = (int)((a >> 16) & 0xFF);
    int r1 = (int)(b & 0xFF), g1 = (int)((b >> 8) & 0xFF), b1 = (int)((b >> 16) & 0xFF);
    int r = (int)(r0 + (r1 - r0) * t + 0.5f);
    int g = (int)(g0 + (g1 - g0) * t + 0.5f);
    int bl = (int)(b0 + (b1 - b0) * t + 0.5f);
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (bl < 0) bl = 0; else if (bl > 255) bl = 255;
    return RGBA(r, g, bl, 255);
}

/* Returns 1 if every UTF-8 codepoint in s is in ASCII/Latin-1 (<= 0xFF), which
 * is covered by psp5_home.prx's embedded proportional font. */
static int is_latin1_utf8(const char *s)
{
    if (!s || !*s)
        return 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        if (*p < 0x80) {
            p += 1;
        } else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
            unsigned int cp = ((unsigned int)(*p & 0x1F) << 6) | (unsigned int)(p[1] & 0x3F);
            if (cp > 0xFF)
                return 0;
            p += 2;
        } else {
            return 0;
        }
    }
    return 1;
}

static void copy_label(char *dst, size_t dst_sz, StrId id, const char *fallback)
{
    const char *s = L(id);
    if (!is_latin1_utf8(s))
        s = fallback;
    snprintf(dst, dst_sz, "%s", s);
}

static void build_home_cfg(HomeThemeConfig *c)
{
    const Theme *t = theme_cur();
    memset(c, 0, sizeof(*c));
    c->magic = HOME_CFG_MAGIC;
    c->version = HOME_CFG_VERSION;
    c->size = (uint32_t)sizeof(*c);

    if (t->ink) {
        const ThemeInk *ink = t->ink;
        if (!ink->dark) {
            c->panel_top   = ink->panel_hi;
            c->panel_bot   = ink->panel_alt;
            c->surface_alt = ink->panel_deep;
            c->border      = ink->border;
            c->accent      = ink->graphite;
            c->text        = ink->text;
            c->text_dim    = ink->text_dim;
            c->sel_fill    = ink->sel_fill;
            c->sel_ink     = ink->sel_ink;
            c->sel_edge    = ink->sel_edge;
            c->is_light    = 1;
        } else {
            c->panel_top   = ink->panel;
            c->panel_bot   = ink->panel_deep;
            c->surface_alt = ink->panel_hi;
            c->border      = ink->border_hi;
            c->accent      = theme_toggle_on(t);
            c->text        = ink->text;
            c->text_dim    = ink->text_dim;
            c->sel_fill    = ink->sel_fill;
            c->sel_ink     = ink->sel_ink;
            c->sel_edge    = ink->sel_edge;
            c->is_light    = 0;
        }
        c->ok_col     = ink->ok;
        c->warn_col   = ink->warn;
        c->err_col    = ink->err;
        c->sym_cross  = ink->sym[THEME_SYM_CROSS];
        c->sym_circle = ink->sym[THEME_SYM_CIRCLE];
    } else {
        c->panel_top   = mix_rgba(t->stop, RGBA(0, 0, 0, 255), 0.25f);
        c->panel_bot   = mix_rgba(t->sbottom, RGBA(0, 0, 0, 255), 0.12f);
        c->surface_alt = mix_rgba(t->card, RGBA(255, 255, 255, 255), 0.12f);
        c->border      = mix_rgba(t->stop, t->accent, 0.42f);
        c->accent      = (t == theme_get(0)) ? RGBA(56, 130, 246, 255) : t->accent;
        c->text        = RGBA(240, 240, 245, 255);
        c->text_dim    = RGBA(166, 174, 190, 255);
        c->sel_fill    = RGBA(236, 236, 240, 255);
        c->sel_ink     = RGBA(18, 22, 30, 255);
        c->sel_edge    = 0;
        c->ok_col      = RGBA(78, 198, 128, 255);
        c->warn_col    = RGBA(240, 184, 92, 255);
        c->err_col     = RGBA(232, 92, 86, 255);
        c->sym_cross   = 0;
        c->sym_circle  = 0;
        c->is_light    = 0;
    }

    c->confirm_circle = sys_confirm_is_circle() ? 1 : 0;
    c->time_12h       = (g_dt_time == DT_TIME_12) ? 1 : 0;
    c->dst            = (g_dt_dst <= DT_DST_ADD) ? g_dt_dst : DT_DST_KEEP;
    c->battery_mode   = (g_battery <= 2) ? g_battery : 1;
    c->is_launcher    = sys_is_launcher() ? 1 : 0;

    snprintf(c->lbl_title_fallback, sizeof(c->lbl_title_fallback), "PSP5 Game Menu");
    copy_label(c->lbl_resume, sizeof(c->lbl_resume), S_HOME_RESUME, "Resume Game");
    if (c->is_launcher)
        copy_label(c->lbl_quit, sizeof(c->lbl_quit), S_HOME_EXIT_PSP5, "Exit to PSP5");
    else
        copy_label(c->lbl_quit, sizeof(c->lbl_quit), S_HOME_QUIT, "Quit Game");
    copy_label(c->lbl_brightness, sizeof(c->lbl_brightness), S_BRIGHTNESS, "Brightness");
    copy_label(c->lbl_volume, sizeof(c->lbl_volume), S_VOLUME, "Volume");
    copy_label(c->lbl_muted, sizeof(c->lbl_muted), S_HOME_MUTED, "Muted");
    copy_label(c->lbl_select, sizeof(c->lbl_select), S_SELECT, "Select");
    copy_label(c->lbl_back, sizeof(c->lbl_back), S_BACK, "Back");

    c->checksum = home_cfg_hash(c);
}

static int write_file_atomic(const char *path, const void *data, int len)
{
    char tmp[112], bak[112];
    int nt = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int nb = snprintf(bak, sizeof(bak), "%s.bak", path);
    if (nt < 0 || nt >= (int)sizeof(tmp) || nb < 0 || nb >= (int)sizeof(bak))
        return 0;

    SceUID fd = sceIoOpen(tmp, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0)
        return 0;

    const unsigned char *p = data;
    int off = 0, ok = 1;
    while (off < len) {
        int wr = sceIoWrite(fd, p + off, len - off);
        if (wr <= 0) {
            ok = 0;
            break;
        }
        off += wr;
    }
    sceIoClose(fd);
    if (!ok) {
        sceIoRemove(tmp);
        return 0;
    }

    SceIoStat st;
    int existed = sceIoGetstat(path, &st) >= 0;
    if (existed) {
        sceIoRemove(bak);
        if (sceIoRename(path, bak) < 0) {
            sceIoRemove(tmp);
            return 0;
        }
    }
    if (sceIoRename(tmp, path) < 0) {
        if (existed)
            sceIoRename(bak, path);
        sceIoRemove(tmp);
        return 0;
    }
    if (existed)
        sceIoRemove(bak);
    return 1;
}

void homeplugin_write_cfg(void)
{
    HomeThemeConfig cfg;
    build_home_cfg(&cfg);

    char path[96];
    snprintf(path, sizeof(path), "%s/home.cfg", PSP5_DATA_DIR);

    if (s_has_cfg_hash && s_last_cfg_hash == cfg.checksum) {
        SceIoStat st;
        if (sceIoGetstat(path, &st) >= 0 && st.st_size == (SceOff)sizeof(cfg))
            return;
    }

    sceIoMkdir(PSP5_DATA_DIR, 0777);
    if (write_file_atomic(path, &cfg, (int)sizeof(cfg))) {
        s_last_cfg_hash = cfg.checksum;
        s_has_cfg_hash = 1;
    }
}

static int prx_matches_embedded(const char *path)
{
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0 || st.st_size != (SceOff)PSP5_HOME_PRX_SIZE)
        return 0;

    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return 0;

    unsigned char buf[1024];
    u32 h = 2166136261u;
    int total = 0;
    for (;;) {
        int n = sceIoRead(fd, buf, sizeof(buf));
        if (n <= 0)
            break;
        for (int i = 0; i < n; i++) {
            h ^= buf[i];
            h *= 16777619u;
        }
        total += n;
    }
    sceIoClose(fd);
    return total == (int)PSP5_HOME_PRX_SIZE && h == PSP5_HOME_PRX_HASH;
}

int homeplugin_deploy_prx(void)
{
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", PSP5_DATA_DIR, HOME_PRX_FILENAME);

    if (prx_matches_embedded(path))
        return 1;

    sceIoMkdir(PSP5_DATA_DIR, 0777);
    return write_file_atomic(path, PSP5_HOME_PRX, (int)PSP5_HOME_PRX_SIZE);
}

int homeplugin_is_enabled(void)
{
    plugins_load(sys_ark_dir());
    return plugins_is_enabled_by_name(HOME_PRX_FILENAME);
}

int homeplugin_set_enabled(int on)
{
    char prx_path[96];
    snprintf(prx_path, sizeof(prx_path), "%s/%s", PSP5_DATA_DIR, HOME_PRX_FILENAME);

    if (on) {
        if (!homeplugin_deploy_prx())
            return 0;
        homeplugin_write_cfg();
    }

    int ok = plugins_set_entry(sys_ark_dir(), "game", prx_path, on ? 1 : 0);
    if (ok)
        g_ingame_home = on ? 1 : 0;
    return ok;
}

void homeplugin_sync(void)
{
    int enabled = homeplugin_is_enabled();
    g_ingame_home = enabled ? 1 : 0;
    if (enabled) {
        char prx_path[96];
        snprintf(prx_path, sizeof(prx_path), "%s/%s", PSP5_DATA_DIR, HOME_PRX_FILENAME);
        if (!homeplugin_deploy_prx())
            return;
        homeplugin_write_cfg();
        plugins_set_entry(sys_ark_dir(), "game", prx_path, 1);
    }
}
