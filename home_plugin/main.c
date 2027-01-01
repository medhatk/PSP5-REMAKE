/* PSP5 REMAKE – Safe kernel PRX plugin for PSP5-themed in-game HOME menu.
 *
 * Works with PSP games (UMD/ISO/CSO/ZSO/PSN) and Homebrew on ARK-4 & ARK-5 (6.60 & 6.61).
 * Safety architecture:
 *  - Zero flash0 writes; 100% RAM/Memory Stick plugin, cleanly removable.
 *  - Skips VSH/XMB, PS1/POPS, Custom Launcher (VBOOT), PSP5 itself, Recovery,
 *    and CFW flashers immediately inside module_start() before creating any thread.
 *  - Reads PARAM.SFO (disc0:/PSP_GAME/PARAM.SFO or EBOOT.PBP) BEFORE pausing any
 *    user threads to prevent UMD/MS I/O mutex deadlocks.
 *  - Suspends only actively running user-mode threads, mutes hardware audio during
 *    pause to avoid DMA buzzing, and always restores mute & popup states on exit.
 */
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspimpose_driver.h>
#include <pspinit.h>
#include <psploadexec_kernel.h>
#include <psppower.h>
#include <psprtc.h>
#include <pspsdk.h>
#include <pspthreadman_kernel.h>
#include <systemctrl.h>
#include <systemctrl_se.h>
#include <string.h>

#include "home_shared.h"
#include "fb.h"
#include "menu_ui.h"

PSP_MODULE_INFO("PSP5_HOME", PSP_MODULE_KERNEL, 1, 0);

/* Use libpspkernel.a's standard InitForKernel stub (ver=0x0000) for 6.60/6.61 compatibility. */
#undef sceKernelInitKeyConfig
extern int sceKernelInitKeyConfig(void);

#define NID_IMPOSE_GET_POPUP     0x0F341BE4u
#define NID_IMPOSE_SET_POPUP     0x5595A71Au
#define NID_IMPOSE_SET_POPUP_660 0xC08C41EFu
#define NID_IMPOSE_GET_PARAM     0x531C9778u
#define NID_IMPOSE_GET_PARAM_660 0xDC3BECFFu
#define NID_IMPOSE_SET_PARAM     0x810FB7FBu
#define NID_IMPOSE_SET_PARAM_660 0x3C318569u
#define NID_IMPOSE_GET_LANG      0x24FD7BCFu
#define NID_SCTRL_GET_INIT_PARAM 0xFCE44FB8u

#define MAX_PAUSED_THREADS  256
#define BRIGHT_MAX_STD      3
#define VOL_MAX             30
#define VOL_POLL_TICKS      3  /* poll hardware volume every 3 frames (~50 ms) */
#define VOL_REMUTE_DEBOUNCE 20 /* ~333 ms after VOL+/VOL- release before re-muting */
#define SFO_MAGIC           0x46535000u /* "\0PSF" */
#define PBP_MAGIC           0x50425000u /* "\0PBP" */

typedef int (*fn_get_popup_t)(void);
typedef int (*fn_set_popup_t)(int value);
typedef int (*fn_get_param_t)(int param);
typedef int (*fn_set_param_t)(int param, int value);
typedef int (*fn_get_lang_t)(int *lang, int *button);
typedef int (*fn_get_init_param_t)(const char *name, u16 *type, u32 *len, void *buf);

static fn_get_popup_t      s_get_popup;
static fn_set_popup_t      s_set_popup;
static fn_get_param_t      s_get_param;
static fn_set_param_t      s_set_param;
static fn_get_lang_t       s_get_lang;
static fn_get_init_param_t s_get_init_param;

static volatile int s_running = 1;
static SceUID s_main_thid = -1;
static char s_prx_dir[128];

static SceUID s_paused_thids[MAX_PAUSED_THREADS];
static int s_paused_count;

static char s_cached_title[64];
static char s_cached_id[20];
static int s_game_info_loaded;
static unsigned char s_sfo_buf[4096];
static SceUID s_all_thids[MAX_PAUSED_THREADS];

static HomeMenuState s_menu;

static int contains_ci(const char *hay, const char *needle)
{
    if (!hay || !needle || !*needle)
        return 0;
    for (const char *h = hay; *h; h++) {
        const char *a = h;
        const char *b = needle;
        while (*a && *b) {
            char ca = *a;
            char cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
            if (ca != cb)
                break;
            a++;
            b++;
        }
        if (!*b)
            return 1;
    }
    return 0;
}

static void str_copy(char *dst, int dst_sz, const char *src)
{
    if (!dst || dst_sz <= 0)
        return;
    if (!src) {
        dst[0] = 0;
        return;
    }
    int i = 0;
    while (i + 1 < dst_sz && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static void str_cat(char *dst, int dst_sz, const char *src)
{
    if (!dst || dst_sz <= 0 || !src)
        return;
    int i = 0;
    while (i < dst_sz && dst[i])
        i++;
    while (i + 1 < dst_sz && *src)
        dst[i++] = *src++;
    if (i < dst_sz)
        dst[i] = 0;
}

static void clean_title(char *s)
{
    if (!s)
        return;
    int w = 0, prev_sp = 1;
    for (int i = 0; s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\r' || c == '\n' || c == '\t')
            c = ' ';
        if (c == ' ') {
            if (!prev_sp)
                s[w++] = ' ';
            prev_sp = 1;
        } else {
            s[w++] = (char)c;
            prev_sp = 0;
        }
    }
    while (w > 0 && s[w - 1] == ' ')
        w--;
    s[w] = 0;
}

/* Returns 1 if s is non-empty and all UTF-8 codepoints fit in our Latin-1 bitmap font. */
static int is_displayable_latin1(const char *s)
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

static u32 read_le32(const unsigned char *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u16 read_le16(const unsigned char *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static int sfo_find_str(const unsigned char *sfo, u32 sfo_size, const char *key, char *out, int out_sz)
{
    if (!sfo || sfo_size < 20 || read_le32(sfo) != SFO_MAGIC || !out || out_sz < 2)
        return 0;
    u32 key_tbl  = read_le32(sfo + 8);
    u32 data_tbl = read_le32(sfo + 12);
    u32 count    = read_le32(sfo + 16);
    if (count > 64 || 20u + count * 16u > sfo_size ||
        key_tbl >= sfo_size || data_tbl >= sfo_size)
        return 0;

    u32 klen = (u32)strlen(key);
    for (u32 i = 0; i < count; i++) {
        const unsigned char *ent = sfo + 20u + i * 16u;
        u32 rel_k = read_le16(ent + 0);
        u32 len   = read_le32(ent + 4);
        u32 rel_d = read_le32(ent + 12);
        if (rel_k >= sfo_size - key_tbl)
            continue;
        u32 koff = key_tbl + rel_k;
        if (klen >= sfo_size - koff)
            continue;
        int match = 1;
        for (u32 k = 0; k < klen; k++) {
            if (sfo[koff + k] != (unsigned char)key[k]) {
                match = 0;
                break;
            }
        }
        if (!match || sfo[koff + klen] != 0)
            continue;
        if (rel_d >= sfo_size - data_tbl)
            return 0;
        u32 doff = data_tbl + rel_d;
        if (len > sfo_size - doff)
            len = sfo_size - doff;
        if (len >= (u32)out_sz)
            len = (u32)out_sz - 1;
        memcpy(out, sfo + doff, len);
        out[len] = 0;
        return 1;
    }
    return 0;
}

static int parse_sfo_from_file(const char *path, char *title, int title_sz, char *disc_id, int id_sz)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    int n = sceIoRead(fd, s_sfo_buf, sizeof(s_sfo_buf));
    sceIoClose(fd);
    if (n < 20 || read_le32(s_sfo_buf) != SFO_MAGIC)
        return 0;
    int ok = 0;
    if (title && title_sz > 0 && !title[0] && sfo_find_str(s_sfo_buf, (u32)n, "TITLE", title, title_sz))
        ok = 1;
    if (disc_id && id_sz > 0 && !disc_id[0] && sfo_find_str(s_sfo_buf, (u32)n, "DISC_ID", disc_id, id_sz))
        ok = 1;
    return ok;
}

static int parse_sfo_from_pbp(const char *path, char *title, int title_sz, char *disc_id, int id_sz)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    unsigned char hdr[40];
    if (sceIoRead(fd, hdr, sizeof(hdr)) != (int)sizeof(hdr) || read_le32(hdr) != PBP_MAGIC) {
        sceIoClose(fd);
        return 0;
    }
    u32 sfo_off = read_le32(hdr + 8);
    u32 sfo_end = read_le32(hdr + 12);
    if (sfo_off < 40 || sfo_end <= sfo_off || sfo_off > 16384) {
        sceIoClose(fd);
        return 0;
    }
    /* Skip any extra gap past 40-byte PBP header without needing sceIoLseek */
    u32 skip = sfo_off - 40u;
    while (skip > 0) {
        u32 chunk = skip > sizeof(s_sfo_buf) ? (u32)sizeof(s_sfo_buf) : skip;
        int r = sceIoRead(fd, s_sfo_buf, (int)chunk);
        if (r <= 0) {
            sceIoClose(fd);
            return 0;
        }
        skip -= (u32)r;
    }
    u32 to_read = sfo_end - sfo_off;
    if (to_read > sizeof(s_sfo_buf))
        to_read = sizeof(s_sfo_buf);
    int n = sceIoRead(fd, s_sfo_buf, (int)to_read);
    sceIoClose(fd);
    if (n < 20 || read_le32(s_sfo_buf) != SFO_MAGIC)
        return 0;

    int ok = 0;
    if (title && title_sz > 0 && !title[0] && sfo_find_str(s_sfo_buf, (u32)n, "TITLE", title, title_sz))
        ok = 1;
    if (disc_id && id_sz > 0 && !disc_id[0] && sfo_find_str(s_sfo_buf, (u32)n, "DISC_ID", disc_id, id_sz))
        ok = 1;
    return ok;
}

static void extract_path_name(const char *path, char *out, int out_sz)
{
    if (!path || !path[0] || !out || out_sz < 2)
        return;
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == ':')
            base = p + 1;
    }
    /* For ".../GameFolder/EBOOT.PBP", use the parent folder name */
    if (contains_ci(base, "EBOOT.PBP")) {
        const char *end = base - 1;
        while (end > path && *end == '/')
            end--;
        const char *start = end;
        while (start > path && start[-1] != '/' && start[-1] != ':')
            start--;
        int len = (int)(end - start + 1);
        if (len > 0) {
            if (len >= out_sz) len = out_sz - 1;
            memcpy(out, start, (size_t)len);
            out[len] = 0;
            clean_title(out);
            return;
        }
    }
    str_copy(out, out_sz, base);
    /* Strip .iso / .cso / .zso / .pbp extension */
    int len = (int)strlen(out);
    if (len > 4 && out[len - 4] == '.')
        out[len - 4] = 0;
    clean_title(out);
}

static int resolve_impose(void)
{
    u32 fp;
    fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_SET_POPUP);
    if (!fp)
        fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_SET_POPUP_660);
    if (!fp)
        fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose", NID_IMPOSE_SET_POPUP);
    s_set_popup = (fn_set_popup_t)(uintptr_t)fp;

    fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_GET_POPUP);
    if (!fp)
        fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose", NID_IMPOSE_GET_POPUP);
    s_get_popup = (fn_get_popup_t)(uintptr_t)fp;

    fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_GET_PARAM);
    if (!fp)
        fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_GET_PARAM_660);
    s_get_param = (fn_get_param_t)(uintptr_t)fp;

    fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_SET_PARAM);
    if (!fp)
        fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_SET_PARAM_660);
    s_set_param = (fn_set_param_t)(uintptr_t)fp;

    fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_IMPOSE_GET_LANG);
    if (!fp)
        fp = sctrlHENFindFunction("sceImpose_Driver", "sceImpose", NID_IMPOSE_GET_LANG);
    s_get_lang = (fn_get_lang_t)(uintptr_t)fp;

    fp = sctrlHENFindFunction("SystemControl", "SystemCtrlForKernel", NID_SCTRL_GET_INIT_PARAM);
    s_get_init_param = (fn_get_init_param_t)(uintptr_t)fp;
    return s_set_popup != NULL;
}

static int impose_get(int param)
{
    return s_get_param ? s_get_param(param) : -1;
}

static int impose_set(int param, int value)
{
    return s_set_param ? s_set_param(param, value) : -1;
}

static void set_home_popup(int enabled)
{
    if (s_set_popup)
        s_set_popup(enabled);
}

static int starts_with_ci(const char *s, const char *prefix)
{
    if (!s || !prefix)
        return 0;
    while (*prefix) {
        char a = *s++, b = *prefix++;
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b)
            return 0;
    }
    return 1;
}

/* Fast boot-path check safe to call directly inside module_start (before spawning any thread). */
static int should_skip_init_path(void)
{
    if (sceKernelInitKeyConfig() != PSP_INIT_KEYCONFIG_GAME)
        return 1;

    const char *init_file = sceKernelInitFileName();
    if (init_file && init_file[0]) {
        /* UMD / ISO / CSO / ZSO games boot from disc0: — never skip them on substring matches. */
        if (starts_with_ci(init_file, "disc0:"))
            return 0;
        if (contains_ci(init_file, "/PSP5/") ||
            contains_ci(init_file, "/PSP5_") ||
            contains_ci(init_file, "/PSP5_REMAKE/") ||
            contains_ci(init_file, "/VBOOT.PBP") ||
            contains_ci(init_file, "/RECOVERY/") ||
            contains_ci(init_file, "/ARK_01234/") ||
            contains_ci(init_file, "/ARK_LOADER/") ||
            contains_ci(init_file, "/CHRONOSWITCH") ||
            contains_ci(init_file, "/CIPL_FLASHER/") ||
            contains_ci(init_file, "/CIPL/") ||
            contains_ci(init_file, "/INFINITY/"))
            return 1;
    }
    return 0;
}

static int should_skip_current_app(void)
{
    if (should_skip_init_path())
        return 1;

    if (sceKernelFindModuleByName("PSP5_REMAKE") != NULL ||
        sceKernelFindModuleByName("PSP5") != NULL ||
        sceKernelFindModuleByName("ARK_Launcher") != NULL ||
        sceKernelFindModuleByName("arkMenu") != NULL)
        return 1;

    return 0;
}

static int try_load_cfg_file(const char *path, HomeThemeConfig *out)
{
    HomeThemeConfig tmp;
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    int n = sceIoRead(fd, &tmp, sizeof(tmp));
    sceIoClose(fd);
    if (n == (int)sizeof(tmp) && home_cfg_valid(&tmp)) {
        *out = tmp;
        return 1;
    }
    return 0;
}

static void load_theme_cfg(HomeThemeConfig *out)
{
    char path[160];
    if (s_prx_dir[0]) {
        str_copy(path, sizeof(path), s_prx_dir);
        str_cat(path, sizeof(path), "home.cfg");
        if (try_load_cfg_file(path, out))
            return;
    }
    if (try_load_cfg_file("ef0:/PSP5/home.cfg", out))
        return;
    if (try_load_cfg_file("ms0:/PSP5/home.cfg", out))
        return;

    home_menu_default_cfg(out);
    if (s_get_lang) {
        int lang = 0, btn = 1;
        if (s_get_lang(&lang, &btn) >= 0)
            out->confirm_circle = (btn == 0) ? 1 : 0;
    }
}

/* Read real game title & DISC_ID while user threads are running (never while paused). */
static void load_game_info_once(void)
{
    if (s_game_info_loaded)
        return;
    s_game_info_loaded = 1;
    s_cached_title[0] = 0;
    s_cached_id[0] = 0;

    /* 1. Try SystemControl's in-memory PARAM.SFO helper if exported */
    if (s_get_init_param) {
        u16 ptype = 0;
        u32 plen = sizeof(s_cached_title) - 1;
        if (s_get_init_param("TITLE", &ptype, &plen, s_cached_title) != 0)
            s_cached_title[0] = 0;
        plen = sizeof(s_cached_id) - 1;
        if (s_get_init_param("DISC_ID", &ptype, &plen, s_cached_id) != 0)
            s_cached_id[0] = 0;
    }

    /* 2. Universal PSP game path: disc0:/PSP_GAME/PARAM.SFO (works for UMD, ISO, CSO, ZSO, PSN) */
    if (!s_cached_title[0] || !s_cached_id[0]) {
        parse_sfo_from_file("disc0:/PSP_GAME/PARAM.SFO",
                            s_cached_title, sizeof(s_cached_title),
                            s_cached_id, sizeof(s_cached_id));
    }

    /* 3. Homebrew / PBP path: read PARAM.SFO directly from EBOOT.PBP */
    const char *init_file = sceKernelInitFileName();
    if (!s_cached_title[0] && init_file && init_file[0] && contains_ci(init_file, ".PBP")) {
        parse_sfo_from_pbp(init_file,
                           s_cached_title, sizeof(s_cached_title),
                           s_cached_id, sizeof(s_cached_id));
    }

    clean_title(s_cached_title);
    clean_title(s_cached_id);

    /* 4. If title is empty or non-Latin (e.g. Japanese/CJK SFO), fall back to ISO or folder name */
    if (!is_displayable_latin1(s_cached_title)) {
        char alt[64];
        alt[0] = 0;
        const char *umd = sctrlSEGetUmdFile();
        if (umd && umd[0])
            extract_path_name(umd, alt, sizeof(alt));
        if (!is_displayable_latin1(alt) && init_file && init_file[0])
            extract_path_name(init_file, alt, sizeof(alt));
        if (is_displayable_latin1(alt))
            str_copy(s_cached_title, sizeof(s_cached_title), alt);
        else if (is_displayable_latin1(s_cached_id))
            str_copy(s_cached_title, sizeof(s_cached_title), s_cached_id);
        else
            s_cached_title[0] = 0;
    }
}

/* Suspend only active user-mode threads and record them so resume is exact. */
static void pause_user_threads(void)
{
    int count = 0;
    SceUID self = sceKernelGetThreadId();
    s_paused_count = 0;

    if (sceKernelGetThreadmanIdList(SCE_KERNEL_TMID_Thread, s_all_thids, MAX_PAUSED_THREADS, &count) < 0)
        return;

    for (int i = 0; i < count && s_paused_count < MAX_PAUSED_THREADS; i++) {
        SceUID th = s_all_thids[i];
        if (th == self)
            continue;
        SceKernelThreadInfo info;
        memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        if (sceKernelReferThreadStatus(th, &info) < 0)
            continue;
        if (!(info.attr & PSP_THREAD_ATTR_USER))
            continue;
        if (info.status & (PSP_THREAD_SUSPEND | PSP_THREAD_STOPPED | PSP_THREAD_KILLED))
            continue;
        if (sceKernelSuspendThread(th) == 0)
            s_paused_thids[s_paused_count++] = th;
    }
}

static void resume_user_threads(void)
{
    for (int i = 0; i < s_paused_count; i++)
        sceKernelResumeThread(s_paused_thids[i]);
    s_paused_count = 0;
}

static void read_clock_status(HomeMenuState *st)
{
    ScePspDateTime dt;
    memset(&dt, 0, sizeof(dt));
    if (sceRtcGetCurrentClockLocalTime(&dt) < 0) {
        if (sceRtcGetCurrentClock(&dt, 0) < 0) {
            u64 tick = 0;
            if (sceRtcGetCurrentTick(&tick) >= 0)
                sceRtcSetTick(&dt, &tick);
        }
    }
    int hour = (int)dt.hour;
    int delta = (st->cfg.dst == 0) ? -1 : (st->cfg.dst == 2) ? 1 : 0;
    hour = (hour + delta + 24) % 24;
    st->hour = hour;
    st->minute = (int)dt.minute % 60;
}

static void read_battery_status(HomeMenuState *st)
{
    st->bat_present = scePowerIsBatteryExist() > 0 ? 1 : 0;
    if (st->bat_present) {
        int pct = scePowerGetBatteryLifePercent();
        st->bat_pct = (pct >= 0 && pct <= 100) ? pct : -1;
        st->bat_charging = scePowerIsBatteryCharging() > 0 ? 1 : 0;
        int mins = scePowerGetBatteryLifeTime();
        st->bat_mins = (mins > 0 && mins < 6000) ? mins : -1;
    } else {
        st->bat_pct = -1;
        st->bat_charging = 0;
        st->bat_mins = -1;
    }
}

static void wait_buttons_released(u32 mask, int max_ms)
{
    SceCtrlData pad;
    int elapsed = 0;
    while (elapsed < max_ms && s_running) {
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(&pad, 1);
        if (!(pad.Buttons & mask))
            break;
        sceKernelDelayThread(15000);
        elapsed += 15;
    }
}

static void flush_fb_if_ram(const HomeFb *fb, int is_ram)
{
    if (!is_ram || !fb->base)
        return;
    int bpp = (fb->fmt == HOME_FMT_8888) ? 4 : 2;
    sceKernelDcacheWritebackInvalidateRange(fb->base, (unsigned int)(fb->stride * fb->h * bpp));
}

static void run_home_menu(void)
{
    /* All file I/O (game SFO & home.cfg) completes BEFORE suspending game threads */
    load_game_info_once();
    memset(&s_menu, 0, sizeof(s_menu));
    load_theme_cfg(&s_menu.cfg);
    str_copy(s_menu.game_title, sizeof(s_menu.game_title), s_cached_title);
    str_copy(s_menu.game_id, sizeof(s_menu.game_id), s_cached_id);

    /* Freeze game threads cleanly */
    pause_user_threads();

    /* Record user's real mute state & volume, then pause-mute to avoid audio DMA buzz */
    int prev_mute = impose_get(PSP_IMPOSE_MUTE);
    int init_vol = impose_get(PSP_IMPOSE_MAIN_VOLUME);
    int user_muted = (prev_mute > 0) ? 1 : 0;
    int did_pause_mute = 0;
    if (prev_mute == 0 && s_set_param) {
        impose_set(PSP_IMPOSE_MUTE, 1);
        did_pause_mute = 1;
    }

    /* Let any in-flight GPU frame settle */
    sceDisplayWaitVblankStart();
    sceKernelDelayThread(10000);

    /* Query active display framebuffer */
    void *topaddr = NULL;
    int bufwidth = 0, pixfmt = 0;
    if (sceDisplayGetFrameBuf(&topaddr, &bufwidth, &pixfmt, PSP_DISPLAY_SETBUF_IMMEDIATE) < 0 ||
        !topaddr || bufwidth < HOME_FB_W || bufwidth > 1024 || pixfmt < 0 || pixfmt > 3) {
        if (did_pause_mute)
            impose_set(PSP_IMPOSE_MUTE, 0);
        resume_user_threads();
        return;
    }

    uintptr_t addr = (uintptr_t)topaddr;
    u32 bpp = (pixfmt == HOME_FMT_8888) ? 4u : 2u;
    u32 fb_bytes = (u32)bufwidth * (u32)HOME_FB_H * bpp;
    int is_ram = 0;
    int valid_fb = 0;
    if (addr >= 0x04000000u && addr < 0x04200000u && fb_bytes <= 0x04200000u - addr) {
        sceKernelDcacheWritebackInvalidateRange((void *)addr, fb_bytes);
        addr |= 0x40000000u; /* uncached VRAM mirror */
        valid_fb = 1;
    } else if (addr >= 0x44000000u && addr < 0x44200000u && fb_bytes <= 0x44200000u - addr) {
        valid_fb = 1;
    } else {
#ifdef __PSP__
        uintptr_t phys = addr & ~0x40000000u;
        if (phys >= 0x08800000u && phys < 0x0C000000u && fb_bytes <= 0x0C000000u - phys) {
            is_ram = 1;
            valid_fb = 1;
        }
#else
        if (addr >= 0x04000000u) {
            is_ram = 1;
            valid_fb = 1;
        }
#endif
    }
    if (!valid_fb) {
        if (did_pause_mute)
            impose_set(PSP_IMPOSE_MUTE, 0);
        resume_user_threads();
        return;
    }

    HomeFb fb;
    fb.base = (void *)addr;
    fb.stride = bufwidth;
    fb.fmt = pixfmt;
    fb.w = HOME_FB_W;
    fb.h = HOME_FB_H;

    /* Query live brightness, volume, clock, battery */
    int br = impose_get(PSP_IMPOSE_BACKLIGHT_BRIGHTNESS);
    if (br >= 0 && br <= 100) {
        int hw_max = (scePowerIsPowerOnline() > 0) ? BRIGHT_MAX_STD : (BRIGHT_MAX_STD - 1);
        s_menu.has_brightness = 1;
        s_menu.brightness = br;
        s_menu.brightness_max = (br > hw_max) ? br : hw_max;
    }

    int last_hw_vol = -1;
    int vol_dirty = 0;
    if (init_vol >= 0 && init_vol <= VOL_MAX) {
        s_menu.has_volume = 1;
        s_menu.volume = init_vol;
        s_menu.vol_muted = user_muted;
        last_hw_vol = init_vol;
    }

    read_clock_status(&s_menu);
    read_battery_status(&s_menu);
    home_menu_build(&s_menu);

    /* Initial render: one-time darkened game backdrop + shadow, then opaque PSP5 card */
    sceDisplayWaitVblankStart();
    home_menu_draw_backdrop(&fb, &s_menu);
    home_menu_draw_card(&fb, &s_menu);
    flush_fb_if_ram(&fb, is_ram);

    /* Wait until user releases the initial HOME press */
    wait_buttons_released(PSP_CTRL_HOME, 800);

    u32 ok_btn   = s_menu.cfg.confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    u32 back_btn = s_menu.cfg.confirm_circle ? PSP_CTRL_CROSS  : PSP_CTRL_CIRCLE;
    u32 prev_btns = 0;
    {
        SceCtrlData init_pad;
        memset(&init_pad, 0, sizeof(init_pad));
        sceCtrlPeekBufferPositive(&init_pad, 1);
        prev_btns = init_pad.Buttons;
    }

    int rep_dir = 0;
    int rep_ticks = 0;
    int lr_dir = 0;
    int lr_ticks = 0;
    int status_ticks = 0;
    int vol_poll_ticks = 0;
    int remute_ticks = 0;
    int dirty = 0;
    HomeMenuAction pending_act = HM_ACT_NONE;

    while (s_running && pending_act == HM_ACT_NONE) {
        sceDisplayWaitVblankStart();

        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(&pad, 1);

        u32 held = (pad.Buttons & PSP_CTRL_HOLD) ? 0u : pad.Buttons;
        u32 pressed = held & ~prev_btns;
        prev_btns = held;

        if (pressed)
            scePowerTick(PSP_POWER_TICK_DISPLAY);

        /* Up/Down navigation with repeat */
        int vdir = 0;
        if (held & PSP_CTRL_UP)   vdir = -1;
        if (held & PSP_CTRL_DOWN) vdir = 1;
        if (vdir == 0) {
            rep_dir = 0;
            rep_ticks = 0;
        } else if (vdir != rep_dir) {
            rep_dir = vdir;
            rep_ticks = 19;
            if (vdir < 0) home_menu_on_up(&s_menu);
            else          home_menu_on_down(&s_menu);
            dirty = 1;
        } else if (--rep_ticks <= 0) {
            rep_ticks = 5;
            if (vdir < 0) home_menu_on_up(&s_menu);
            else          home_menu_on_down(&s_menu);
            dirty = 1;
        }

        /* Left/Right adjustment for Brightness */
        int hdir = 0;
        if (held & PSP_CTRL_LEFT)  hdir = -1;
        if (held & PSP_CTRL_RIGHT) hdir = 1;
        int do_lr = 0;
        if (hdir == 0) {
            lr_dir = 0;
            lr_ticks = 0;
        } else if (hdir != lr_dir) {
            lr_dir = hdir;
            lr_ticks = 18;
            do_lr = hdir;
        } else if (--lr_ticks <= 0) {
            lr_ticks = 5;
            do_lr = hdir;
        }

        if (do_lr != 0) {
            int delta = 0;
            HomeMenuAction lr_act = home_menu_on_lr(&s_menu, do_lr, &delta);
            if (lr_act == HM_ACT_BRIGHT_DELTA && s_menu.has_brightness) {
                int nb = s_menu.brightness + delta;
                if (nb < 0) nb = 0;
                if (nb > s_menu.brightness_max) nb = s_menu.brightness_max;
                if (nb != s_menu.brightness) {
                    int prev_br = s_menu.brightness;
                    impose_set(PSP_IMPOSE_BACKLIGHT_BRIGHTNESS, nb);
                    int actual = impose_get(PSP_IMPOSE_BACKLIGHT_BRIGHTNESS);
                    s_menu.brightness = (actual >= 0 && actual <= 100) ? actual : nb;
                    if (delta > 0 && s_menu.brightness <= prev_br)
                        s_menu.brightness_max = s_menu.brightness;
                    else if (s_menu.brightness > s_menu.brightness_max)
                        s_menu.brightness_max = s_menu.brightness;
                    dirty = 1;
                }
            } else if (lr_act == HM_ACT_VOL_DELTA && s_menu.has_volume && s_set_param) {
                int nv = s_menu.volume + delta;
                if (nv < 0) nv = 0;
                if (nv > VOL_MAX) nv = VOL_MAX;
                if (nv != s_menu.volume || (user_muted && nv > 0)) {
                    s_menu.volume = nv;
                    vol_dirty = 1;
                    if (user_muted && nv > 0) {
                        user_muted = 0;
                        did_pause_mute = 1;
                    }
                    s_menu.vol_muted = user_muted;
                    dirty = 1;
                }
            }
        }

        /* Physical HOME closes menu immediately */
        if (pressed & PSP_CTRL_HOME) {
            pending_act = HM_ACT_RESUME;
        } else if (pressed & ok_btn) {
            pending_act = home_menu_on_confirm(&s_menu);
            dirty = 1;
        } else if (pressed & back_btn) {
            pending_act = home_menu_on_cancel(&s_menu);
            dirty = 1;
        }

        /* Fast hardware volume polling (every frame while VOL+/VOL- held, else every 3 frames) */
        if (s_menu.has_volume && pending_act == HM_ACT_NONE) {
            int vol_btn_held = (held & (PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN)) ? 1 : 0;
            if (vol_btn_held) {
                remute_ticks = VOL_REMUTE_DEBOUNCE;
                if (user_muted && impose_get(PSP_IMPOSE_MUTE) == 0) {
                    user_muted = 0;
                    did_pause_mute = 1;
                    s_menu.vol_muted = 0;
                    dirty = 1;
                }
            }
            if (vol_btn_held || ++vol_poll_ticks >= VOL_POLL_TICKS) {
                vol_poll_ticks = 0;
                int cur_vol = impose_get(PSP_IMPOSE_MAIN_VOLUME);
                if (cur_vol >= 0 && cur_vol <= VOL_MAX && cur_vol != last_hw_vol) {
                    last_hw_vol = cur_vol;
                    s_menu.volume = cur_vol;
                    vol_dirty = 0;
                    if (user_muted && cur_vol > 0) {
                        user_muted = 0;
                        did_pause_mute = 1;
                    }
                    s_menu.vol_muted = user_muted;
                    if (did_pause_mute && !vol_btn_held)
                        remute_ticks = VOL_REMUTE_DEBOUNCE;
                    dirty = 1;
                }
            }
            if (!vol_btn_held && remute_ticks > 0) {
                if (--remute_ticks == 0 && did_pause_mute && impose_get(PSP_IMPOSE_MUTE) == 0)
                    impose_set(PSP_IMPOSE_MUTE, 1);
            }
        }

        /* Periodically refresh clock, battery, and brightness (~0.5s) */
        if (++status_ticks >= 30) {
            status_ticks = 0;
            int old_h = s_menu.hour, old_m = s_menu.minute;
            int old_pct = s_menu.bat_pct, old_chg = s_menu.bat_charging;
            int old_br = s_menu.brightness;

            read_clock_status(&s_menu);
            read_battery_status(&s_menu);
            if (s_menu.has_brightness) {
                int cur_br = impose_get(PSP_IMPOSE_BACKLIGHT_BRIGHTNESS);
                int hw_max = (scePowerIsPowerOnline() > 0) ? BRIGHT_MAX_STD : (BRIGHT_MAX_STD - 1);
                if (cur_br >= 0 && cur_br <= 100)
                    s_menu.brightness = cur_br;
                int want_max = (s_menu.brightness > hw_max) ? s_menu.brightness : hw_max;
                if (want_max != s_menu.brightness_max) {
                    s_menu.brightness_max = want_max;
                    dirty = 1;
                }
            }

            if (old_h != s_menu.hour || old_m != s_menu.minute ||
                old_pct != s_menu.bat_pct || old_chg != s_menu.bat_charging ||
                old_br != s_menu.brightness) {
                dirty = 1;
            }
        }

        if (dirty && pending_act == HM_ACT_NONE) {
            home_menu_draw_card(&fb, &s_menu);
            flush_fb_if_ram(&fb, is_ram);
            dirty = 0;
        }
    }

    const u32 release_mask = PSP_CTRL_HOME | PSP_CTRL_CROSS | PSP_CTRL_CIRCLE |
                             PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT;

    if (pending_act == HM_ACT_QUIT) {
        if (did_pause_mute)
            impose_set(PSP_IMPOSE_MUTE, user_muted);
        if (vol_dirty && !user_muted && s_menu.has_volume && s_set_param) {
            sceDisplayWaitVblankStart();
            if (impose_get(PSP_IMPOSE_MUTE) == 0)
                impose_set(PSP_IMPOSE_MAIN_VOLUME, s_menu.volume);
        }
        set_home_popup(1);
        sceKernelDelayThread(50000);
        sctrlKernelExitVSH(NULL);
        resume_user_threads();
    } else {
        wait_buttons_released(release_mask, 1200);
        if (did_pause_mute)
            impose_set(PSP_IMPOSE_MUTE, user_muted);
        if (vol_dirty && !user_muted && s_menu.has_volume && s_set_param) {
            sceDisplayWaitVblankStart();
            if (impose_get(PSP_IMPOSE_MUTE) == 0)
                impose_set(PSP_IMPOSE_MAIN_VOLUME, s_menu.volume);
        }
        resume_user_threads();
    }
}

static int main_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;

    u32 k1 = pspSdkSetK1(0);

    for (int i = 0; i < 60 && s_running; i++) {
        if (sctrlHENIsSystemBooted())
            break;
        sceKernelDelayThread(100000);
    }
    if (!s_running) {
        pspSdkSetK1(k1);
        return 0;
    }

    sceKernelDelayThread(400000);
    if (!s_running) {
        pspSdkSetK1(k1);
        return 0;
    }

    if (should_skip_current_app()) {
        pspSdkSetK1(k1);
        return 0;
    }

    if (!resolve_impose()) {
        pspSdkSetK1(k1);
        return 0;
    }

    /* Cache real game title & DISC_ID eagerly while disc0:/ms0: are uncontended */
    load_game_info_once();

    wait_buttons_released(PSP_CTRL_HOME, 1000);
    set_home_popup(0);

    int popup_suppressed = 1;
    int home_was_down = 0;
    int recheck_ticks = 0;

    while (s_running) {
        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(&pad, 1);

        int held_home = (!(pad.Buttons & PSP_CTRL_HOLD) && (pad.Buttons & PSP_CTRL_HOME)) ? 1 : 0;

        if (++recheck_ticks >= 40) {
            recheck_ticks = 0;
            if (!held_home && s_get_popup && s_get_popup() != 0) {
                set_home_popup(0);
                popup_suppressed = 1;
            }
        }

        if (held_home && !home_was_down) {
            run_home_menu();
            home_was_down = 1;
            recheck_ticks = 0;
        } else if (!held_home) {
            home_was_down = 0;
        }

        sceKernelDelayThread(25000);
    }

    if (popup_suppressed)
        set_home_popup(1);

    pspSdkSetK1(k1);
    return 0;
}

int module_start(SceSize args, void *argp)
{
    if (should_skip_init_path())
        return 0;

    s_prx_dir[0] = 0;
    if (args > 0 && argp) {
        const char *self = (const char *)argp;
        int len = (int)args;
        if (len >= (int)sizeof(s_prx_dir))
            len = (int)sizeof(s_prx_dir) - 1;
        int last_slash = -1;
        for (int i = 0; i < len && self[i]; i++) {
            s_prx_dir[i] = self[i];
            if (self[i] == '/')
                last_slash = i;
        }
        s_prx_dir[last_slash >= 0 ? last_slash + 1 : 0] = 0;
    }

    s_running = 1;
    s_main_thid = sceKernelCreateThread("psp5_home_thr", main_thread, 0x18, 0x2000, 0, NULL);
    if (s_main_thid >= 0 && sceKernelStartThread(s_main_thid, 0, NULL) < 0) {
        sceKernelDeleteThread(s_main_thid);
        s_main_thid = -1;
    }

    return 0;
}

int module_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    s_running = 0;
    if (s_main_thid >= 0) {
        SceUInt timeout = 1500000;
        if (sceKernelWaitThreadEnd(s_main_thid, &timeout) < 0)
            sceKernelTerminateDeleteThread(s_main_thid);
        else
            sceKernelDeleteThread(s_main_thid);
        s_main_thid = -1;
    }
    if (s_paused_count > 0)
        resume_user_threads();
    u32 k1 = pspSdkSetK1(0);
    set_home_popup(1);
    pspSdkSetK1(k1);
    return 0;
}
