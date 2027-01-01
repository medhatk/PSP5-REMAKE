/* psp5 – made by 08Weber */
/* Volymknapparna går direkt till systemet, och en vanlig app kan inte läsa dem. Volymen
 * finns i kärnans sceImposeGetParam: ARK hittar funktionen (och översätter NID:en för
 * 6.60/6.61) och kubridge anropar den i kärnläge. Ändras värdet visas indikatorn. */
#include <pspkernel.h>
#include <pspimpose_driver.h>
#include <psppower.h>
#include <psprtc.h>
#include <kubridge.h>
#include <systemctrl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "osd.h"
#include "config.h"
#include "gfx.h"
#include "image.h"
#include "lang.h"
#include "launch.h"
#include "sound.h"
#include "system.h"
#include "theme.h"
#include "testrun.h"

#define NID_GET_PARAM     0x531C9778 /* sceImposeGetParam (ARK översätter) */
#define NID_GET_PARAM_660 0xDC3BECFF /* samma i 6.60/6.61, om översättningen saknas */
#define MAX_VOLUME 30
#define SHOW_TIME  1.6f /* sekunder efter senaste ändringen */
#define CHARGE_POLL_S       0.20f /* power status polling cadence */
#define CHARGE_DURATION     2.65f /* total halo animation length (~2.65 s) */
#define CHARGE_UNPLUG_HOLD  1.20f /* continuous unplugged time before re-arming 0->1 trigger */
#define CHARGE_COOLDOWN_S   3.50f /* minimum seconds between charging triggers (DC jack bounce guard) */
#define CHARGE_EARLY_FADE   0.25f /* smooth early fade-out if unplugged mid-animation */
#define PI_F                3.14159265f

static void *s_get_param; /* kärnadress, NULL = går inte att läsa (t.ex. PPSSPP) */
static int s_volume = -1, s_muted = -1;
static float s_shown;     /* tid kvar att visa */
static float s_anim;      /* 0→1 in-/uttoning */
static float s_level;     /* animerad stapel 0–1 */
static int s_want_shot;   /* 1 = spara nästa bildruta som PNG */
static int s_shot_done;   /* 1 = en ny skärmbild sparades nyss */
static float s_shot_shown, s_shot_anim;

/* Charging connection halo state (edge-triggered 0 -> 1) */
static int s_chg_state = -1;      /* -1 = baseline not read yet, 0 = unplugged, 1 = plugged */
static float s_chg_poll;          /* countdown to next scePower poll */
static float s_chg_off_time;      /* continuous time reading unplugged */
static float s_chg_cooldown;      /* anti-bounce cooldown timer */
static float s_chg_time = -1.0f;  /* >= 0 while halo animation is running */
static float s_chg_early;         /* 0 = normal, > 0 = early fade-out timer when unplugged */
static int s_chg_pct = -1;        /* battery percentage (0..100, or -1 if AC-only/unknown) */
static int s_chg_wake;            /* 1 once per trigger to wake a darkened display */

void osd_power_resync(void)
{
    s_chg_state = -1;
    s_chg_poll = 0.0f;
    s_chg_off_time = 0.0f;
    s_chg_time = -1.0f;
    s_chg_early = 0.0f;
    s_chg_wake = 0;
}

int osd_take_charge_wake(void)
{
    int w = s_chg_wake;
    s_chg_wake = 0;
    return w;
}

int osd_charge_active(void)
{
    return s_chg_time >= 0.0f;
}

void osd_init(void)
{
    s_get_param = NULL;
    s_volume = s_muted = -1;
    s_shown = s_anim = 0;
    s_chg_cooldown = 0.0f;
    osd_power_resync();
    if (!launch_supported())
        return;
    u32 f = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_GET_PARAM);
    if (!f)
        f = sctrlHENFindFunction("sceImpose_Driver", "sceImpose_driver", NID_GET_PARAM_660);
    s_get_param = (void *)f;
}

static int get_param(int param)
{
    if (!s_get_param)
        return -1;
    KernelCallArg a = { 0 };
    a.arg1 = param;
    if (kuKernelCall(s_get_param, &a) < 0)
        return -1;
    return (int)a.ret1;
}

void osd_request_screenshot(void)
{
    s_want_shot = 1;
}

int osd_take_screenshot_done(void)
{
    int done = s_shot_done;
    s_shot_done = 0;
    return done;
}

void osd_capture(const u32 *vram, int stride)
{
    if (!s_want_shot || !vram)
        return;
    s_want_shot = 0;
    char dir1[64], dir2[64], path[128];
    snprintf(dir1, sizeof(dir1), "%s/PICTURE", g_root);
    snprintf(dir2, sizeof(dir2), "%s/PICTURE/PSP5", g_root);
    sceIoMkdir(dir1, 0777);
    sceIoMkdir(dir2, 0777);
    ScePspDateTime now;
    memset(&now, 0, sizeof(now));
    if (sceRtcGetCurrentClockLocalTime(&now) < 0)
        now.year = 2026, now.month = 1, now.day = 1;
    static int s_seq;
    for (int k = 0; k < 1000; k++) {
        int seq = (s_seq + k) % 1000;
        if (seq == 0)
            snprintf(path, sizeof(path), "%s/psp5_%04d%02d%02d_%02d%02d%02d.png", dir2,
                     now.year, now.month, now.day, now.hour, now.minute, now.second);
        else
            snprintf(path, sizeof(path), "%s/psp5_%04d%02d%02d_%02d%02d%02d_%03d.png", dir2,
                     now.year, now.month, now.day, now.hour, now.minute, now.second, seq);
        SceIoStat st;
        if (sceIoGetstat(path, &st) < 0) {
            s_seq = (seq + 1) % 1000;
            break;
        }
    }
    if (img_save_png(path, vram, SCREEN_W, SCREEN_H, stride)) {
        s_shot_shown = 2.0f;
        s_shot_done = 1;
        sound_play(SND_TOAST);
    } else {
        sound_play(SND_ERROR);
    }
}

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static u32 mix_rgb_alpha(u32 a, u32 b, float t, int alpha)
{
    if (alpha <= 0)
        return 0;
    if (alpha > 255)
        alpha = 255;
    t = clamp01(t);
    int r = (int)((a & 0xFF) + ((int)(b & 0xFF) - (int)(a & 0xFF)) * t + 0.5f);
    int g = (int)(((a >> 8) & 0xFF) + ((int)((b >> 8) & 0xFF) - (int)((a >> 8) & 0xFF)) * t + 0.5f);
    int bl = (int)(((a >> 16) & 0xFF) + ((int)((b >> 16) & 0xFF) - (int)((a >> 16) & 0xFF)) * t + 0.5f);
    return RGBA(r, g, bl, alpha);
}

static int read_power_state(int *pct_out)
{
    int tc = testrun_charging();
    if (tc >= 0) {
        int tb = testrun_battery();
        *pct_out = (tb >= 0 && tb <= 100) ? tb : 78;
        return tc > 0;
    }
    int exist = scePowerIsBatteryExist() > 0;
    int chg = exist && scePowerIsBatteryCharging() > 0;
    int online = scePowerIsPowerOnline() > 0;
    int pct = exist ? scePowerGetBatteryLifePercent() : -1;
    if (pct < 0 || pct > 100)
        pct = -1;
    *pct_out = pct;
    return (chg || online) ? 1 : 0;
}

static void update_charging_osd(float dt)
{
    if (s_chg_cooldown > 0.0f) {
        s_chg_cooldown -= dt;
        if (s_chg_cooldown < 0.0f)
            s_chg_cooldown = 0.0f;
    }

    int forced = testrun_charging() >= 0;
    s_chg_poll -= dt;
    if (s_chg_state < 0 || forced || s_chg_poll <= 0.0f) {
        float step = forced ? dt : (s_chg_state < 0 ? 0.0f : CHARGE_POLL_S);
        s_chg_poll = CHARGE_POLL_S;
        int pct = -1;
        int plugged = read_power_state(&pct);
        if (s_chg_state < 0) {
            /* First sample after boot/resume: establish baseline without firing. */
            s_chg_state = plugged;
            s_chg_off_time = plugged ? 0.0f : CHARGE_UNPLUG_HOLD;
        } else if (plugged) {
            s_chg_off_time = 0.0f;
            if (s_chg_state == 0) {
                s_chg_state = 1;
                if (g_charge_fx && (forced || s_chg_cooldown <= 0.0f)) {
                    s_chg_time = 0.0f;
                    s_chg_early = 0.0f;
                    s_chg_pct = pct;
                    s_chg_cooldown = CHARGE_COOLDOWN_S;
                    s_chg_wake = 1;
                    sound_play(SND_CHARGE);
                }
            } else if (s_chg_time >= 0.0f) {
                s_chg_pct = pct;
            }
        } else {
            s_chg_off_time += step;
            float hold = forced ? 0.0f : CHARGE_UNPLUG_HOLD;
            if (s_chg_time >= 0.0f && s_chg_early <= 0.0f && s_chg_off_time >= (forced ? 0.0f : 0.45f))
                s_chg_early = 0.001f;
            if (s_chg_state == 1 && s_chg_off_time >= hold)
                s_chg_state = 0;
        }
    }

    if (!g_charge_fx) {
        s_chg_time = -1.0f;
        s_chg_early = 0.0f;
        s_chg_wake = 0;
        return;
    }

    if (s_chg_time >= 0.0f) {
        s_chg_time += dt;
        if (s_chg_early > 0.0f) {
            s_chg_early += dt;
            if (s_chg_early >= CHARGE_EARLY_FADE) {
                s_chg_time = -1.0f;
                s_chg_early = 0.0f;
                return;
            }
        }
        if (s_chg_time >= CHARGE_DURATION) {
            s_chg_time = -1.0f;
            s_chg_early = 0.0f;
        }
    }
}

void osd_update(float dt)
{
    static float s_poll;
    s_poll -= dt;
    if (s_volume < 0 || s_poll <= 0.0f) {
        s_poll = 0.10f;
        int vol = get_param(PSP_IMPOSE_MAIN_VOLUME), mute = get_param(PSP_IMPOSE_MUTE);
        if (testrun_volume() >= 0) { /* testskriptet låtsas trycka på volymknapparna */
            vol = testrun_volume() & 0xFF;
            mute = testrun_volume() >> 8;
        }
        if (vol >= 0 && vol <= MAX_VOLUME) {
            /* första avläsningen visas inte – bara ändringar */
            if (s_volume >= 0 && (vol != s_volume || (mute >= 0 && mute != s_muted)))
                s_shown = SHOW_TIME;
            s_volume = vol;
            s_muted = mute > 0;
        }
    }
    if (s_shown > 0)
        s_shown -= dt;
    float target = s_shown > 0 ? 1 : 0;
    float lv = s_muted ? 0 : s_volume / (float)MAX_VOLUME;
    if (g_reduce_motion) {
        s_anim = target;
        s_level = lv;
    } else {
        s_anim += (target - s_anim) * (1 - expf(-(target > s_anim ? 18.0f : 8.0f) * dt));
        s_level += (lv - s_level) * (1 - expf(-20.0f * dt));
    }

    if (s_shot_shown > 0)
        s_shot_shown -= dt;
    float st = s_shot_shown > 0 ? 1 : 0;
    if (g_reduce_motion)
        s_shot_anim = st;
    else
        s_shot_anim += (st - s_shot_anim) * (1 - expf(-(st > s_shot_anim ? 18.0f : 8.0f) * dt));

    update_charging_osd(dt);
}

/* Högtalare (låda + kon) med ljudvågor efter nivån, eller ett kryss när ljudet är av */
static void draw_speaker(float x, float y, float level, int muted, u32 c, u32 dim)
{
    gfx_rect(x, y - 3, 4, 6, c);
    float cone[8] = { x + 3.5f, y - 3, x + 9, y - 7.5f, x + 3.5f, y + 3, x + 9, y + 7.5f };
    u32 cc[4] = { c, c, c, c };
    gfx_quad(cone, cc);
    if (muted) {
        float a[4] = { x + 12, y - 4, x + 19, y + 4 }, b[4] = { x + 19, y - 4, x + 12, y + 4 };
        gfx_stroke(a, cc, 2, 1.6f);
        gfx_stroke(b, cc, 2, 1.6f);
        return;
    }
    for (int k = 0; k < 3; k++) { /* tre bågar, de som inte når upp är svaga */
        float r = 5 + k * 3.5f, pts[10];
        u32 col = level > (k + 0.5f) / 3.5f ? c : dim, cols[5] = { col, col, col, col, col };
        for (int i = 0; i < 5; i++) {
            float ang = (-40 + i * 20) * 3.14159265f / 180;
            pts[i * 2] = x + 9 + cosf(ang) * r;
            pts[i * 2 + 1] = y + sinf(ang) * r;
        }
        gfx_stroke(pts, cols, 5, 1.4f);
    }
}

static void draw_camera(float cx, float cy, u32 c, u32 bg)
{
    gfx_round_rect(cx - 4, cy - 6.5f, 8, 3, 1, c);
    gfx_round_rect(cx - 8, cy - 4.5f, 16, 10.5f, 2, c);
    gfx_circle(cx, cy + 0.7f, 3.6f, bg);
    gfx_circle(cx, cy + 0.7f, 2.0f, c);
}

static void draw_bolt(float cx, float cy, float s, u32 color)
{
    float bolt[12] = {
        cx + 1.6f * s, cy - 5.2f * s,
        cx - 2.6f * s, cy + 0.9f * s,
        cx - 0.2f * s, cy + 0.9f * s,
        cx - 1.6f * s, cy + 5.2f * s,
        cx + 2.6f * s, cy - 0.9f * s,
        cx + 0.2f * s, cy - 0.9f * s
    };
    gfx_fan(cx, cy, bolt, 6, color);
}

static void draw_circle_ring(float cx, float cy, float r, float width, u32 color)
{
    enum { SEGS = 56 };
    float pts[(SEGS + 1) * 2];
    u32 cols[SEGS + 1];
    for (int i = 0; i <= SEGS; i++) {
        float ang = (2.0f * PI_F * i) / SEGS;
        pts[i * 2] = cx + cosf(ang) * r;
        pts[i * 2 + 1] = cy + sinf(ang) * r;
        cols[i] = color;
    }
    gfx_stroke(pts, cols, SEGS + 1, width);
}

static void draw_charging_halo(const Theme *th)
{
    if (s_chg_time < 0.0f || !g_charge_fx)
        return;

    float t = s_chg_time;
    float enter = clamp01(t / (g_reduce_motion ? 0.14f : 0.34f));
    float exit_start = CHARGE_DURATION - (g_reduce_motion ? 0.20f : 0.48f);
    float exit_p = clamp01((t - exit_start) / (CHARGE_DURATION - exit_start));

    float e_in = 1.0f - (1.0f - enter) * (1.0f - enter) * (1.0f - enter);
    float e_out = 1.0f - exit_p * exit_p;
    float early = s_chg_early > 0.0f ? (1.0f - clamp01(s_chg_early / CHARGE_EARLY_FADE)) : 1.0f;
    float a = e_in * e_out * early;
    if (a < 0.005f)
        return;

    float sc = 1.0f;
    if (!g_reduce_motion) {
        /* Subtle spring pop-in with ~3% overshoot, settling cleanly at 1.0 */
        float inv = enter - 1.0f;
        float back = 1.0f + 1.5f * inv * inv * inv + 0.5f * inv * inv;
        sc = (0.78f + 0.22f * back) * (1.0f - 0.08f * exit_p);
    }

    float cx = SCREEN_W * 0.5f;
    float cy = SCREEN_H * 0.5f;
    int allow_glow = !(th->ink && th->ink->no_glow);
    float pulse = g_reduce_motion ? 0.90f : (0.82f + 0.18f * sinf(t * 4.2f));

    u32 green = THEME_INK(th, ok, RGBA(76, 224, 138, 255));
    u32 mint = RGBA(176, 255, 212, 255);
    u32 bg_col = THEME_INK(th, graphite, RGBA(18, 21, 28, 255));
    u32 fg_col = THEME_INK(th, text_inverse, RGBA(242, 244, 248, 255));

    /* 1. Expanding outer shockwave halos (iOS / One UI style charging pulse) */
    if (!g_reduce_motion && allow_glow) {
        gfx_blend_add(1);
        for (int k = 0; k < 2; k++) {
            float rt = t - k * 0.14f;
            if (rt > 0.0f && rt < 0.88f) {
                float rp = rt / 0.88f;
                float re = 1.0f - (1.0f - rp) * (1.0f - rp);
                float r_wave = (38.0f + 46.0f * re) * sc;
                float w_wave = (6.8f - 4.2f * rp) * sc;
                int wa = (int)((1.0f - rp) * (1.0f - rp) * (k == 0 ? 125.0f : 72.0f) * e_out * early);
                if (wa > 1)
                    draw_circle_ring(cx, cy, r_wave, w_wave, COLOR_ALPHA(k == 0 ? green : mint, wa));
            }
        }
        gfx_dot(cx, cy, 66.0f * sc, COLOR_ALPHA(green, (int)(54.0f * a * pulse)), 1);
        gfx_blend_add(0);
    }

    /* 2. Soft shadow + translucent circular medallion for legibility on every theme/video */
    gfx_dot(cx, cy + 3.0f * sc, 54.0f * sc, RGBA(0, 0, 0, (int)(135.0f * a)), 1);
    gfx_circle(cx, cy, 45.0f * sc, COLOR_ALPHA(bg_col, (int)(224.0f * a)));
    if (allow_glow) {
        gfx_blend_add(1);
        gfx_dot(cx, cy, 38.0f * sc, COLOR_ALPHA(green, (int)(34.0f * a * pulse)), 1);
        gfx_blend_add(0);
    }

    /* 3. Background circular track */
    float ring_r = 36.5f * sc;
    float ring_w = 4.2f * sc;
    draw_circle_ring(cx, cy, ring_r, ring_w, COLOR_ALPHA(fg_col, (int)(38.0f * a)));

    /* 4. Sweeping progress arc from 12 o'clock clockwise to battery percentage */
    float target_frac = s_chg_pct >= 0 ? (s_chg_pct / 100.0f) : 1.0f;
    if (target_frac < 0.05f)
        target_frac = 0.05f;
    if (target_frac > 1.0f)
        target_frac = 1.0f;
    float sweep_p = 1.0f;
    if (!g_reduce_motion) {
        float sp = clamp01((t - 0.06f) / 0.78f);
        sweep_p = 1.0f - (1.0f - sp) * (1.0f - sp) * (1.0f - sp);
    }
    float cur_frac = target_frac * sweep_p;
    if (cur_frac > 0.005f) {
        enum { MAX_ARC = 60 };
        int segs = (int)(cur_frac * MAX_ARC + 0.5f);
        if (segs < 4)
            segs = 4;
        if (segs > MAX_ARC)
            segs = MAX_ARC;

        float pts[(MAX_ARC + 1) * 2];
        u32 glow_cols[MAX_ARC + 1];
        u32 core_cols[MAX_ARC + 1];
        float start_ang = -PI_F * 0.5f;
        float span_ang = 2.0f * PI_F * cur_frac;
        int core_a = (int)(250.0f * a);
        int glow_a = (int)(80.0f * a * pulse);

        for (int i = 0; i <= segs; i++) {
            float u = (float)i / (float)segs;
            float ang = start_ang + span_ang * u;
            pts[i * 2] = cx + cosf(ang) * ring_r;
            pts[i * 2 + 1] = cy + sinf(ang) * ring_r;
            glow_cols[i] = COLOR_ALPHA(green, glow_a);
            core_cols[i] = mix_rgb_alpha(green, mint, u * 0.55f, core_a);
        }

        if (allow_glow) {
            gfx_blend_add(1);
            gfx_stroke(pts, glow_cols, segs + 1, ring_w * 2.2f);
            gfx_blend_add(0);
        }
        gfx_stroke(pts, core_cols, segs + 1, ring_w);

        /* Rounded arc caps + luminous leading tip */
        float cap_r = ring_w * 0.5f;
        gfx_circle(pts[0], pts[1], cap_r, core_cols[0]);
        gfx_circle(pts[segs * 2], pts[segs * 2 + 1], cap_r, core_cols[segs]);
        if (allow_glow) {
            gfx_blend_add(1);
            gfx_dot(pts[segs * 2], pts[segs * 2 + 1], 7.5f * sc,
                    COLOR_ALPHA(mint, (int)(175.0f * a * pulse)), 1);
            gfx_blend_add(0);
        }
    }

    /* 5. Center lightning bolt + battery percentage + localized charging label */
    const char *lbl = L(S_ABOUT_CHARGING);
    if (s_chg_pct >= 0) {
        if (allow_glow) {
            gfx_blend_add(1);
            gfx_dot(cx, cy - 13.0f * sc, 11.0f * sc, COLOR_ALPHA(green, (int)(90.0f * a * pulse)), 1);
            gfx_blend_add(0);
        }
        draw_bolt(cx, cy - 13.0f * sc, 1.85f * sc, COLOR_ALPHA(green, (int)(255.0f * a)));

        char pct_buf[8];
        snprintf(pct_buf, sizeof(pct_buf), "%d%%", s_chg_pct);
        text_draw(cx, cy + 10.5f * sc, 0.80f * sc, 1, COLOR_ALPHA(fg_col, (int)(255.0f * a)), ALIGN_CENTER, pct_buf);

        float lsz = text_fit(0.42f * sc, 0.30f * sc, 0, 56.0f * sc, lbl);
        text_draw(cx, cy + 22.5f * sc, lsz, 0, COLOR_ALPHA(green, (int)(225.0f * a)), ALIGN_CENTER, lbl);
    } else {
        if (allow_glow) {
            gfx_blend_add(1);
            gfx_dot(cx, cy - 6.0f * sc, 14.0f * sc, COLOR_ALPHA(green, (int)(95.0f * a * pulse)), 1);
            gfx_blend_add(0);
        }
        draw_bolt(cx, cy - 6.0f * sc, 2.3f * sc, COLOR_ALPHA(green, (int)(255.0f * a)));

        float lsz = text_fit(0.46f * sc, 0.32f * sc, 0, 58.0f * sc, lbl);
        text_draw(cx, cy + 18.0f * sc, lsz, 0, COLOR_ALPHA(fg_col, (int)(235.0f * a)), ALIGN_CENTER, lbl);
    }
}

void osd_draw(void)
{
    const Theme *t = theme_cur();
    u32 bg_col = THEME_INK(t, graphite, RGBA(34, 35, 41, 255));
    u32 fg_col = THEME_INK(t, text_inverse, RGBA(240, 240, 245, 255));
    float next_y = 36.0f;
    if (s_shot_anim >= 0.01f) {
        float a = s_shot_anim;
        const char *msg = L(S_SCREENSHOT_SAVED);
        float max_tw = SCREEN_W - 32.0f - 58.0f;
        char shown[96];
        text_ellipsis(shown, sizeof(shown), msg, 0.54f, max_tw);
        float tw = text_width(0.54f, 0, shown);
        float w = fminf(42.0f + tw + 16.0f, SCREEN_W - 32.0f), h = 28.0f;
        float x = (SCREEN_W - w) / 2.0f, y = next_y - (g_reduce_motion ? 0.0f : (1.0f - a) * 8.0f);
        u32 bg = COLOR_ALPHA(bg_col, (int)(255 * a));
        u32 light = COLOR_ALPHA(fg_col, (int)(255 * a));
        gfx_glow(x, y + 2.0f, w, h, 8, RGBA(0, 0, 0, (int)(120 * a)));
        gfx_round_rect(x, y, w, h, h * 0.5f, bg);
        draw_camera(x + 20.0f, y + h * 0.5f, light, bg);
        text_draw(x + 36.0f, y + h * 0.5f + 4.0f, 0.54f, 0, light, ALIGN_LEFT, shown);
        next_y += (h + 4.0f) * a;
    }
    if (s_anim >= 0.01f && s_volume >= 0) {
        float a = s_anim, w = 192.0f, h = 28.0f;
        float x = (SCREEN_W - w) / 2.0f, y = next_y - (g_reduce_motion ? 0.0f : (1.0f - a) * 8.0f);
        gfx_glow(x, y + 2.0f, w, h, 8, RGBA(0, 0, 0, (int)(120 * a)));
        gfx_round_rect(x, y, w, h, h * 0.5f, COLOR_ALPHA(bg_col, (int)(255 * a)));
        u32 light = COLOR_ALPHA(fg_col, (int)(255 * a)), dim = COLOR_ALPHA(fg_col, (int)(70 * a));
        draw_speaker(x + 15.0f, y + h * 0.5f, s_level, s_muted, light, dim);
        /* stapeln som på PS5: tunn ljus fyllning på en svag bana */
        float bx = x + 44.0f, bw = w - 44.0f - 40.0f, by = y + h * 0.5f - 2.0f;
        u32 track = t->ink ? COLOR_ALPHA(fg_col, (int)(55 * a)) : RGBA(255, 255, 255, (int)(45 * a));
        gfx_round_rect(bx, by, bw, 4, 2, track);
        if (s_level > 0.005f)
            gfx_round_rect(bx, by, fmaxf(4, bw * s_level), 4, 2, light);
        char num[8];
        snprintf(num, sizeof(num), "%d", s_muted ? 0 : s_volume);
        text_draw(x + w - 16.0f, y + h * 0.5f + 4.5f, 0.58f, 0, light, ALIGN_RIGHT, num);
    }
    draw_charging_halo(t);
}
