/* Host unit tests for home_plugin/main.c run_home_menu() volume & mute state machine.
 * Compiles the real home_plugin/main.c against a simulated sceImpose_Driver mock. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "main.c"

/* --- Event log for strict ordering & call-count assertions --- */

typedef enum {
    EV_SUSPEND = 1,
    EV_RESUME,
    EV_VBLANK,
    EV_IMPOSE_GET_VOL,
    EV_IMPOSE_GET_MUTE,
    EV_IMPOSE_SET_VOL,
    EV_IMPOSE_SET_MUTE,
    EV_EXIT_VSH
} EventKind;

typedef struct {
    EventKind kind;
    int       val;
    int       hw_mute_at_call;
    int       loop_frame;
} Event;

#define MAX_EVENTS 4096
#define MAX_STEPS  512

typedef struct {
    u32 buttons;
    int hw_unmute;   /* 1: simulate firmware clearing PSP_IMPOSE_MUTE on physical VOL+/VOL- */
    int hw_vol_set;  /* >= 0: simulate firmware changing PSP_IMPOSE_MAIN_VOLUME to this value */
} FrameStep;

static uint32_t *g_fb;
static Event     g_events[MAX_EVENTS];
static int       g_ev_count;

static FrameStep g_steps[MAX_STEPS];
static int       g_step_count;
static int       g_step_pos;
static int       g_vblanks;
static int       g_loop_frame; /* -1 before main loop enters */
static u32       g_buttons;

static int       g_hw_vol;
static int       g_hw_mute;
static int       g_hw_bright;
static int       g_reject_vol_when_muted;
static int       g_lock_mute_on;
static int       g_vol_writes_while_muted;
static int       g_vol_writes_total;
static int       g_exit_vsh_calls;
static int       g_suspended;

/* Per-frame observations recorded at the start of the NEXT vblank */
static int       g_frame_menu_vol[MAX_STEPS];
static int       g_frame_menu_muted[MAX_STEPS];
static int       g_frame_hw_mute[MAX_STEPS];

static void log_event(EventKind kind, int val)
{
    assert(g_ev_count < MAX_EVENTS);
    g_events[g_ev_count].kind = kind;
    g_events[g_ev_count].val = val;
    g_events[g_ev_count].hw_mute_at_call = g_hw_mute;
    g_events[g_ev_count].loop_frame = g_loop_frame;
    g_ev_count++;
}

/* --- Simulated sceImpose_Driver callbacks --- */

static int mock_set_popup(int value)
{
    (void)value;
    return 0;
}

static int mock_get_popup(void)
{
    return 0;
}

static int mock_impose_get(int param)
{
    if (param == PSP_IMPOSE_MAIN_VOLUME) {
        log_event(EV_IMPOSE_GET_VOL, g_hw_vol);
        return g_hw_vol;
    }
    if (param == PSP_IMPOSE_MUTE) {
        log_event(EV_IMPOSE_GET_MUTE, g_hw_mute);
        return g_hw_mute;
    }
    if (param == PSP_IMPOSE_BACKLIGHT_BRIGHTNESS)
        return g_hw_bright;
    return -1;
}

static int mock_impose_set(int param, int value)
{
    if (param == PSP_IMPOSE_MAIN_VOLUME) {
        log_event(EV_IMPOSE_SET_VOL, value);
        g_vol_writes_total++;
        if (g_hw_mute != 0) {
            g_vol_writes_while_muted++;
            if (g_reject_vol_when_muted)
                return -1; /* simulates firmware ignoring/rejecting volume write while muted */
        }
        g_hw_vol = value;
        return 0;
    }
    if (param == PSP_IMPOSE_MUTE) {
        log_event(EV_IMPOSE_SET_MUTE, value);
        if (!g_lock_mute_on || value != 0)
            g_hw_mute = value ? 1 : 0;
        return 0;
    }
    if (param == PSP_IMPOSE_BACKLIGHT_BRIGHTNESS) {
        g_hw_bright = value;
        return 0;
    }
    return -1;
}

static int mock_impose_get_lang(int *lang, int *button)
{
    if (lang) *lang = 1;
    if (button) *button = 1; /* Cross confirms */
    return 0;
}

/* --- Mock PSP kernel/display/ctrl stubs --- */

SceUID sceIoOpen(const char *path, int flags, int mode)
{
    (void)path; (void)flags; (void)mode;
    return -1;
}

int sceIoRead(SceUID fd, void *buf, int size)
{
    (void)fd; (void)buf; (void)size;
    return -1;
}

int sceIoClose(SceUID fd)
{
    (void)fd;
    return 0;
}

SceUID sceKernelGetThreadId(void) { return 1; }

int sceKernelGetThreadmanIdList(int type, SceUID *readbuf, int readbufsize, int *idcount)
{
    (void)type;
    if (readbufsize < 2)
        return -1;
    readbuf[0] = 1;  /* self */
    readbuf[1] = 42; /* simulated game user thread */
    *idcount = 2;
    return 0;
}

int sceKernelReferThreadStatus(SceUID thid, SceKernelThreadInfo *info)
{
    info->attr = (thid == 42) ? PSP_THREAD_ATTR_USER : 0;
    info->status = 0;
    return 0;
}

int sceKernelSuspendThread(SceUID thid)
{
    if (thid == 42) {
        g_suspended = 1;
        log_event(EV_SUSPEND, thid);
    }
    return 0;
}

int sceKernelResumeThread(SceUID thid)
{
    if (thid == 42) {
        g_suspended = 0;
        log_event(EV_RESUME, thid);
    }
    return 0;
}

int sceKernelDelayThread(SceUInt delay)
{
    (void)delay;
    /* Allows wait_buttons_released() to observe button release without spinning 1200ms */
    g_buttons = 0;
    return 0;
}

void sceKernelDcacheWritebackInvalidateRange(const void *p, unsigned int size)
{
    (void)p; (void)size;
}

void *sceKernelFindModuleByName(const char *name)
{
    (void)name;
    return NULL;
}

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int prio,
                             int stackSize, u32 attr, void *opt)
{
    (void)name; (void)entry; (void)prio; (void)stackSize; (void)attr; (void)opt;
    return 100;
}

int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp)
{
    (void)thid; (void)arglen; (void)argp;
    return 0;
}

int sceKernelWaitThreadEnd(SceUID thid, SceUInt *timeout)
{
    (void)thid; (void)timeout;
    return 0;
}

int sceKernelDeleteThread(SceUID thid)
{
    (void)thid;
    return 0;
}

int sceKernelTerminateDeleteThread(SceUID thid)
{
    (void)thid;
    return 0;
}

int sceCtrlPeekBufferPositive(SceCtrlData *pad, int count)
{
    (void)count;
    memset(pad, 0, sizeof(*pad));
    pad->Buttons = g_buttons;
    return 1;
}

int sceDisplayWaitVblankStart(void)
{
    /* Snapshot state produced by the previous loop frame */
    if (g_loop_frame >= 0 && g_loop_frame < MAX_STEPS) {
        g_frame_menu_vol[g_loop_frame] = s_menu.volume;
        g_frame_menu_muted[g_loop_frame] = s_menu.vol_muted;
        g_frame_hw_mute[g_loop_frame] = g_hw_mute;
    }

    log_event(EV_VBLANK, g_vblanks);
    g_vblanks++;

    /* First 2 vblanks in run_home_menu() are GPU settle + initial card render */
    if (g_vblanks >= 3) {
        g_loop_frame = g_vblanks - 3;
        if (g_step_pos < g_step_count) {
            FrameStep st = g_steps[g_step_pos++];
            g_buttons = st.buttons;
            if (st.hw_unmute)
                g_hw_mute = 0;
            if (st.hw_vol_set >= 0)
                g_hw_vol = st.hw_vol_set;
        } else {
            g_buttons = 0;
        }
    }
    return 0;
}

int sceDisplayGetFrameBuf(void **topaddr, int *bufferwidth, int *pixelformat, int sync)
{
    (void)sync;
    *topaddr = g_fb;
    *bufferwidth = 512;
    *pixelformat = HOME_FMT_8888;
    return 0;
}

int sceKernelInitKeyConfig(void) { return PSP_INIT_KEYCONFIG_GAME; }
const char *sceKernelInitFileName(void) { return "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN"; }

int scePowerIsBatteryExist(void) { return 1; }
int scePowerGetBatteryLifePercent(void) { return 80; }
int scePowerIsBatteryCharging(void) { return 0; }
int scePowerIsPowerOnline(void) { return 0; }
int scePowerGetBatteryLifeTime(void) { return 240; }
int scePowerTick(int type) { (void)type; return 0; }

int sceRtcGetCurrentClockLocalTime(ScePspDateTime *t)
{
    memset(t, 0, sizeof(*t));
    t->hour = 12;
    t->minute = 34;
    return 0;
}

int sceRtcGetCurrentClock(ScePspDateTime *t, int tz) { (void)tz; return sceRtcGetCurrentClockLocalTime(t); }
int sceRtcGetCurrentTick(u64 *tick) { *tick = 0; return 0; }
int sceRtcSetTick(ScePspDateTime *t, const u64 *tick) { (void)t; (void)tick; return 0; }

u32 pspSdkSetK1(u32 k1) { return k1; }

u32 sctrlHENFindFunction(const char *mod, const char *lib, u32 nid)
{
    (void)mod; (void)lib; (void)nid;
    return 0;
}

int sctrlHENIsSystemBooted(void) { return 1; }

int sctrlKernelExitVSH(void *param)
{
    (void)param;
    g_exit_vsh_calls++;
    log_event(EV_EXIT_VSH, 0);
    return 0;
}

const char *sctrlSEGetUmdFile(void) { return ""; }

/* --- Test script builders --- */

static void reset_sim(int init_vol, int init_mute)
{
    memset(g_events, 0, sizeof(g_events));
    memset(g_steps, 0, sizeof(g_steps));
    memset(g_frame_menu_vol, -1, sizeof(g_frame_menu_vol));
    memset(g_frame_menu_muted, -1, sizeof(g_frame_menu_muted));
    memset(g_frame_hw_mute, -1, sizeof(g_frame_hw_mute));
    g_ev_count = 0;
    g_step_count = 0;
    g_step_pos = 0;
    g_vblanks = 0;
    g_loop_frame = -1;
    g_buttons = 0;

    g_hw_vol = init_vol;
    g_hw_mute = init_mute;
    g_hw_bright = 2;
    g_reject_vol_when_muted = 1; /* strict PSP-3000-like impose: rejects volume writes while muted */
    g_lock_mute_on = 0;
    g_vol_writes_while_muted = 0;
    g_vol_writes_total = 0;
    g_exit_vsh_calls = 0;
    g_suspended = 0;

    s_running = 1;
    s_game_info_loaded = 1;
    str_copy(s_cached_title, sizeof(s_cached_title), "Test Game");
    str_copy(s_cached_id, sizeof(s_cached_id), "ULUS12345");
    s_set_popup = mock_set_popup;
    s_get_popup = mock_get_popup;
    s_get_param = mock_impose_get;
    s_set_param = mock_impose_set;
    s_get_lang = mock_impose_get_lang;
    s_get_init_param = NULL;
}

static int push_frame(u32 buttons, int hw_unmute, int hw_vol_set)
{
    assert(g_step_count < MAX_STEPS);
    int idx = g_step_count++;
    g_steps[idx].buttons = buttons;
    g_steps[idx].hw_unmute = hw_unmute;
    g_steps[idx].hw_vol_set = hw_vol_set;
    return idx;
}

static void push_idle(int frames)
{
    for (int i = 0; i < frames; i++)
        push_frame(0, 0, -1);
}

static void push_tap(u32 btn)
{
    push_frame(btn, 0, -1);
    push_frame(0, 0, -1);
}

/* Menu items when brightness & volume exist: [0]=Resume, [1]=Quit, [2]=Brightness, [3]=Volume */
static void nav_to_volume(void)
{
    push_tap(PSP_CTRL_DOWN);
    push_tap(PSP_CTRL_DOWN);
    push_tap(PSP_CTRL_DOWN);
}

static int find_event_from(int start, EventKind kind, int match_val, int val)
{
    for (int i = start; i < g_ev_count; i++) {
        if (g_events[i].kind == kind && (!match_val || g_events[i].val == val))
            return i;
    }
    return -1;
}

/* Case 1: D-pad steps while muted are not lost & staged value commits exactly once on exit */
static void test_dpad_steps_staged_and_committed_once(void)
{
    reset_sim(15, 0);
    nav_to_volume();
    /* 4 D-pad right taps across >12 frames (multiple 3-frame poll cycles) */
    push_tap(PSP_CTRL_RIGHT); /* 16 */
    push_idle(4);
    push_tap(PSP_CTRL_RIGHT); /* 17 */
    push_idle(4);
    push_tap(PSP_CTRL_RIGHT); /* 18 */
    push_idle(4);
    int last_tap = push_frame(PSP_CTRL_RIGHT, 0, -1); /* 19 */
    push_frame(0, 0, -1);
    push_idle(6); /* 2 more 3-frame polls while still paused/muted */
    push_frame(PSP_CTRL_HOME, 0, -1);
    push_idle(2);

    run_home_menu();

    /* Never wrote MAIN_VOLUME while muted; committed exactly once on exit */
    assert(g_vol_writes_while_muted == 0);
    assert(g_vol_writes_total == 1);
    assert(g_hw_vol == 19);
    assert(g_hw_mute == 0);
    assert(g_suspended == 0);
    assert(g_frame_menu_vol[last_tap] == 19);
    assert(g_frame_menu_vol[last_tap + 5] == 19); /* 3-frame poll did not clobber staged value */

    /* Verify strict exit sequence: restore mute -> wait 1 vblank -> commit vol -> resume threads */
    int pause_mute = find_event_from(0, EV_IMPOSE_SET_MUTE, 1, 1);
    assert(pause_mute >= 0);
    int restore_mute = find_event_from(pause_mute + 1, EV_IMPOSE_SET_MUTE, 1, 0);
    assert(restore_mute > pause_mute);
    int commit_vblank = find_event_from(restore_mute + 1, EV_VBLANK, 0, 0);
    assert(commit_vblank > restore_mute);
    int commit_vol = find_event_from(commit_vblank + 1, EV_IMPOSE_SET_VOL, 1, 19);
    assert(commit_vol > commit_vblank);
    assert(g_events[commit_vol].hw_mute_at_call == 0);
    int resume = find_event_from(commit_vol + 1, EV_RESUME, 0, 0);
    assert(resume > commit_vol);

    printf("PASS: test_dpad_steps_staged_and_committed_once\n");
}

/* Case 2a & 2b: User-muted on open; raising volume unmutes & commits once; staying muted never commits */
static void test_user_muted_on_open(void)
{
    /* 2a: user started muted at 10, taps Right twice -> 12, clears user_muted, commits once on exit */
    reset_sim(10, 1);
    nav_to_volume();
    int f1 = push_frame(PSP_CTRL_RIGHT, 0, -1); /* 11, clears user_muted */
    push_frame(0, 0, -1);
    int f2 = push_frame(PSP_CTRL_RIGHT, 0, -1); /* 12 */
    push_frame(0, 0, -1);
    push_idle(4);
    push_frame(PSP_CTRL_HOME, 0, -1);
    push_idle(2);

    run_home_menu();

    assert(g_frame_menu_vol[f1] == 11);
    assert(g_frame_menu_muted[f1] == 0);
    assert(g_frame_hw_mute[f1] == 1); /* hardware stays muted until exit */
    assert(g_frame_menu_vol[f2] == 12);
    assert(g_vol_writes_while_muted == 0);
    assert(g_vol_writes_total == 1);
    assert(g_hw_vol == 12);
    assert(g_hw_mute == 0);

    int unmute = find_event_from(0, EV_IMPOSE_SET_MUTE, 1, 0);
    int vb = find_event_from(unmute + 1, EV_VBLANK, 0, 0);
    int commit = find_event_from(vb + 1, EV_IMPOSE_SET_VOL, 1, 12);
    int resume = find_event_from(commit + 1, EV_RESUME, 0, 0);
    assert(unmute >= 0 && vb > unmute && commit > vb && resume > commit);

    /* 2b: user started muted at 1, taps Left -> 0; stays muted, must NEVER commit while muted */
    reset_sim(1, 1);
    nav_to_volume();
    int fz = push_frame(PSP_CTRL_LEFT, 0, -1); /* 0, remains muted */
    push_frame(0, 0, -1);
    push_idle(4);
    push_frame(PSP_CTRL_HOME, 0, -1);
    push_idle(2);

    run_home_menu();

    assert(g_frame_menu_vol[fz] == 0);
    assert(g_frame_menu_muted[fz] == 1);
    assert(g_vol_writes_while_muted == 0);
    assert(g_vol_writes_total == 0); /* never committed while muted */
    assert(g_hw_mute == 1);
    assert(g_hw_vol == 1);

    printf("PASS: test_user_muted_on_open\n");
}

/* Case 3: Hardware volume button press overrides a staged D-pad change and clears staged flag */
static void test_hw_button_overrides_staged_change(void)
{
    reset_sim(15, 0);
    nav_to_volume();
    push_tap(PSP_CTRL_RIGHT); /* 16 */
    push_tap(PSP_CTRL_RIGHT); /* 17 */
    int f_staged = push_frame(PSP_CTRL_RIGHT, 0, -1); /* 18 */
    push_frame(0, 0, -1);
    push_idle(6); /* 2 poll cycles: staged 18 must survive */
    /* Physical VOLDOWN press: firmware unmutes and drops hw_vol 15 -> 14 */
    int f_hw = push_frame(PSP_CTRL_VOLDOWN, 1, 14);
    push_frame(0, 0, -1);
    push_frame(PSP_CTRL_HOME, 0, -1);
    push_idle(2);

    run_home_menu();

    assert(g_frame_menu_vol[f_staged] == 18);
    assert(g_frame_menu_vol[f_staged + 5] == 18);
    assert(g_frame_menu_vol[f_hw] == 14); /* immediately follows hardware button on same frame */
    assert(g_vol_writes_while_muted == 0);
    assert(g_vol_writes_total == 0); /* staged flag cleared; exit does NOT overwrite hw_vol 14 with 18 */
    assert(g_hw_vol == 14);
    assert(g_hw_mute == 0);

    printf("PASS: test_hw_button_overrides_staged_change\n");
}

/* Case 4: No re-mute while VOLUP/VOLDOWN is held; re-mute only after release debounce;
 * polls every frame while held. */
static void test_no_remute_while_held_and_debounce(void)
{
    reset_sim(12, 0);
    push_idle(2);

    /* Hold VOLUP for 25 frames (> VOL_REMUTE_DEBOUNCE=20): unmutes on frame 0, steps 5 times */
    int hold_start = push_frame(PSP_CTRL_VOLUP, 1, 12);
    int hold_end = hold_start;
    int v = 12;
    for (int i = 1; i < 25; i++) {
        int next_v = (i % 5 == 0) ? ++v : -1;
        hold_end = push_frame(PSP_CTRL_VOLUP, 0, next_v);
    }

    /* Release for 10 frames (< debounce), then re-press VOLUP to reset debounce */
    int rel1_start = push_frame(0, 0, -1);
    push_idle(9);
    int repress = push_frame(PSP_CTRL_VOLUP, 0, ++v); /* 17 */
    /* Release for VOL_REMUTE_DEBOUNCE + 3 frames */
    int rel2_start = push_frame(0, 0, -1);
    push_idle(VOL_REMUTE_DEBOUNCE + 2);
    push_frame(PSP_CTRL_HOME, 0, -1);
    push_idle(2);

    run_home_menu();

    /* Verify ZERO re-mutes during the entire hold, first short release, and re-press,
     * and ZERO re-mutes before debounce finishes on second release */
    int remute_after_release = -1;
    int polls_during_hold = 0;
    for (int i = 0; i < g_ev_count; i++) {
        Event e = g_events[i];
        if (e.kind == EV_IMPOSE_SET_MUTE && e.val == 1 && e.loop_frame >= hold_start) {
            assert(e.loop_frame >= rel2_start + VOL_REMUTE_DEBOUNCE - 1);
            remute_after_release = e.loop_frame;
        }
        if (e.kind == EV_IMPOSE_GET_VOL && e.loop_frame >= hold_start && e.loop_frame <= hold_end)
            polls_during_hold++;
    }

    /* Polled every single frame while VOLUP was held (25 frames) */
    assert(polls_during_hold == 25);
    /* Re-mute happened exactly at debounce completion after second release */
    assert(remute_after_release == rel2_start + VOL_REMUTE_DEBOUNCE - 1);
    assert(g_frame_hw_mute[hold_end] == 0);
    assert(g_frame_hw_mute[rel1_start + 8] == 0);
    assert(g_frame_hw_mute[repress] == 0);
    assert(g_frame_hw_mute[rel2_start + VOL_REMUTE_DEBOUNCE - 2] == 0);
    assert(g_frame_hw_mute[rel2_start + VOL_REMUTE_DEBOUNCE] == 1);
    assert(g_frame_menu_vol[repress] == 17);
    assert(g_vol_writes_total == 0);
    assert(g_hw_vol == 17);
    assert(g_hw_mute == 0);

    printf("PASS: test_no_remute_while_held_and_debounce\n");
}

/* Case 5: 3-frame idle poll cadence & HM_ACT_QUIT commit order */
static void test_idle_poll_cadence_and_quit_commit(void)
{
    reset_sim(20, 0);
    /* 12 idle frames: should poll MAIN_VOLUME at frames 2, 5, 8, 11 (every 3 frames = 4 polls) */
    int idle_start = push_frame(0, 0, -1);
    push_idle(11);
    int idle_end = idle_start + 11;

    /* External volume change (e.g. headphone remote, no VOLUP/VOLDOWN bit) at frame 12 -> picked up within 3 frames */
    int ext_frame = push_frame(0, 0, 22);
    push_idle(3);

    /* Now stage a D-pad change from 22 -> 24, navigate back up to Quit, confirm Quit */
    nav_to_volume();
    push_tap(PSP_CTRL_RIGHT); /* 23 */
    push_tap(PSP_CTRL_RIGHT); /* 24 */
    push_tap(PSP_CTRL_UP);    /* Brightness */
    push_tap(PSP_CTRL_UP);    /* Quit */
    push_frame(PSP_CTRL_CROSS, 0, -1);
    push_idle(2);

    run_home_menu();

    int idle_polls = 0;
    for (int i = 0; i < g_ev_count; i++) {
        if (g_events[i].kind == EV_IMPOSE_GET_VOL &&
            g_events[i].loop_frame >= idle_start && g_events[i].loop_frame <= idle_end)
            idle_polls++;
    }
    assert(idle_polls == 4);
    assert(g_frame_menu_vol[ext_frame + 2] == 22);

    /* Quit path also restores mute -> waits 1 vblank -> commits volume once -> exits VSH -> resumes */
    assert(g_exit_vsh_calls == 1);
    assert(g_vol_writes_while_muted == 0);
    assert(g_vol_writes_total == 1);
    assert(g_hw_vol == 24);
    assert(g_hw_mute == 0);

    int pause_mute = find_event_from(0, EV_IMPOSE_SET_MUTE, 1, 1);
    int restore_mute = find_event_from(pause_mute + 1, EV_IMPOSE_SET_MUTE, 1, 0);
    int vb = find_event_from(restore_mute + 1, EV_VBLANK, 0, 0);
    int commit = find_event_from(vb + 1, EV_IMPOSE_SET_VOL, 1, 24);
    int exit_vsh = find_event_from(commit + 1, EV_EXIT_VSH, 0, 0);
    int resume = find_event_from(exit_vsh + 1, EV_RESUME, 0, 0);
    assert(restore_mute > pause_mute && vb > restore_mute && commit > vb && exit_vsh > commit && resume > exit_vsh);

    printf("PASS: test_idle_poll_cadence_and_quit_commit\n");
}

/* Case 6: D-pad hold auto-repeat while muted + never commits if firmware stays muted on exit */
static void test_dpad_hold_repeat_and_stuck_mute_guard(void)
{
    /* Hold D-pad Right for 29 frames: initial step on frame 0, then repeat at +18, +23, +28 = +4 steps (10 -> 14) */
    reset_sim(10, 0);
    nav_to_volume();
    int hold_end = 0;
    for (int i = 0; i < 29; i++)
        hold_end = push_frame(PSP_CTRL_RIGHT, 0, -1);
    push_frame(0, 0, -1);
    push_frame(PSP_CTRL_HOME, 0, -1);
    push_idle(2);

    run_home_menu();

    assert(g_frame_menu_vol[hold_end] == 14);
    assert(g_vol_writes_while_muted == 0);
    assert(g_vol_writes_total == 1);
    assert(g_hw_vol == 14);

    /* If firmware refuses to clear mute on exit, volume must NOT be committed while muted */
    reset_sim(10, 0);
    g_lock_mute_on = 1;
    nav_to_volume();
    push_tap(PSP_CTRL_RIGHT); /* 11 */
    push_frame(PSP_CTRL_HOME, 0, -1);
    push_idle(2);

    run_home_menu();

    assert(g_vol_writes_while_muted == 0);
    assert(g_vol_writes_total == 0);
    assert(g_hw_mute == 1);
    assert(g_hw_vol == 10);

    printf("PASS: test_dpad_hold_repeat_and_stuck_mute_guard\n");
}

int main(void)
{
    g_fb = calloc(512 * 272, sizeof(uint32_t));
    assert(g_fb != NULL && (uintptr_t)g_fb >= 0x44200000u);

    test_dpad_steps_staged_and_committed_once();
    test_user_muted_on_open();
    test_hw_button_overrides_staged_change();
    test_no_remute_while_held_and_debounce();
    test_idle_poll_cadence_and_quit_commit();
    test_dpad_hold_repeat_and_stuck_mute_guard();

    free(g_fb);
    printf("All 6 home_vol test suites passed.\n");
    return 0;
}
