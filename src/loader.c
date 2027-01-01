/* psp5 – made by 08Weber */
/* Bakgrundstråd som laddar bilder i prioritetsordning:
 * synliga ikoner → begärd bakgrund → ikoner lite längre bort.
 * Bara huvudtråden frigör, och bara platser i läget READY/MISSING. */
#include <pspkernel.h>
#include <stdlib.h>
#include <string.h>
#include "loader.h"
#include "art.h"
#include "music.h"

#define NEAR_RANGE 5  /* laddas före bakgrunden (raden visar ~6 kort) */
#define LOAD_RANGE 14 /* laddas i förväg (biblioteket visar ~17 kort) */
#define KEEP_RANGE 18 /* längre bort än så frigörs */

static const EntryList *s_list;
static IconSlot *s_slots;
static u8 *s_keep;
static SceUID s_thread = -1;
static SceUID s_view_lock = -1;
static volatile int s_quit;
static volatile int s_focus;
static const LoaderView *volatile s_view;

static volatile int s_bg_want = -1;
static volatile int s_bg_done; /* 1 = s_bg_tex/s_bg_index väntar på att hämtas */
static Texture *volatile s_bg_tex;
static Texture *volatile s_bg_logo; /* PIC0, laddas tillsammans med bakgrunden */
static volatile int s_bg_index = -1;

/* omslaget till låten som spelas (index i musiklistan) – samma mönster som bakgrunden */
static volatile int s_cov_want = -1;
static volatile int s_cov_done;
static Texture *volatile s_cov_tex;
static volatile int s_cov_index = -1;

/* Sliding-window LRU pool for music browser covers (album/folder grid + track rows) */
#define COVER_POOL_CAP 24
typedef struct {
    int track;
    int gen;
    u32 epoch;
    u32 last_used;
    u32 fade_stamp;
    volatile int state;
    Texture *tex;
    float shown;
} CoverSlot;
static CoverSlot s_cov_pool[COVER_POOL_CAP];
static volatile u32 s_cov_pool_epoch = 1;

static int load_icon_near(int range)
{
    int pick = -1;
    if (s_view_lock >= 0 && sceKernelWaitSema(s_view_lock, 1, NULL) < 0)
        return 0;
    const LoaderView *v = s_view;
    int focus = s_focus;
    if (v && v->idx && s_slots) {
        for (int d = 0; d <= range && pick < 0; d++) {
            for (int sign = 0; sign < 2 && pick < 0; sign++) {
                int p = sign ? focus - d : focus + d;
                if (p < 0 || p >= v->count)
                    continue;
                int i = v->idx[p];
                if (i < 0 || i >= s_list->count)
                    continue;
                if (s_slots[i].state != SLOT_EMPTY)
                    continue;
                s_slots[i].state = SLOT_LOADING;
                pick = i;
            }
        }
    }
    if (s_view_lock >= 0)
        sceKernelSignalSema(s_view_lock, 1);

    if (pick < 0)
        return 0;
    u32 accent = 0;
    Texture *t = art_load_icon(&s_list->items[pick], &accent);
    s_slots[pick].tex = t;
    s_slots[pick].accent = accent;
    s_slots[pick].shown = 0;
    __sync_synchronize();
    s_slots[pick].state = t ? SLOT_READY : SLOT_MISSING;
    return 1;
}

static int load_bg(void)
{
    if (s_bg_done) /* förra bilden har inte hämtats än – läs önskemålet först efter det */
        return 0;
    int want = s_bg_want;
    if (want < 0 || want >= s_list->count)
        return 0;
    s_bg_tex = art_load_bg(&s_list->items[want]);
    s_bg_logo = art_load_logo(&s_list->items[want]);
    s_bg_index = want;
    __sync_synchronize();
    s_bg_done = 1;
    return 1;
}

static int load_cover(void)
{
    if (s_cov_done)
        return 0;
    int want = s_cov_want;
    const Track *t = want >= 0 ? music_track(want) : NULL;
    if (!t)
        return 0;
    s_cov_tex = art_load_cover(t->path, t->has_album_tag ? t->album : "");
    s_cov_index = want;
    __sync_synchronize();
    s_cov_done = 1;
    return 1;
}

static int load_cover_pool(void)
{
    int best = -1;
    u32 best_used = 0;
    for (int i = 0; i < COVER_POOL_CAP; i++) {
        if (s_cov_pool[i].state == SLOT_QUEUED) {
            if (best < 0 || s_cov_pool[i].last_used > best_used) {
                best = i;
                best_used = s_cov_pool[i].last_used;
            }
        }
    }
    if (best < 0)
        return 0;
    CoverSlot *s = &s_cov_pool[best];
    __sync_synchronize();
    int track = s->track;
    int gen = s->gen;
    u32 ep = s->epoch;
    s->state = SLOT_LOADING;
    __sync_synchronize();

    if (ep != s_cov_pool_epoch || s_quit || gen != music_generation()) {
        s->tex = NULL;
        __sync_synchronize();
        s->state = SLOT_EMPTY;
        return 1;
    }
    const Track *t = track >= 0 ? music_track(track) : NULL;
    Texture *tex = t ? art_load_cover(t->path, t->has_album_tag ? t->album : "") : NULL;
    if (ep != s_cov_pool_epoch || s_quit || gen != music_generation()) {
        tex_free_bg(tex);
        s->tex = NULL;
        __sync_synchronize();
        s->state = SLOT_EMPTY;
        return 1;
    }
    s->tex = tex;
    s->shown = 0.0f;
    __sync_synchronize();
    s->state = tex ? SLOT_READY : SLOT_MISSING;
    return 1;
}

static int loader_thread(SceSize args, void *argp)
{
    while (!s_quit) {
        if (load_icon_near(NEAR_RANGE) || load_bg() || load_cover() || load_cover_pool() || load_icon_near(LOAD_RANGE))
            continue;
        sceKernelDelayThread(8 * 1000);
    }
    return 0;
}

void loader_start(const EntryList *list)
{
    int n = list->count ? list->count : 1;
    s_list = list;
    s_slots = calloc((size_t)n, sizeof(IconSlot));
    s_keep = calloc((size_t)n, 1);
    if (!s_slots || !s_keep) {
        free(s_slots);
        free(s_keep);
        s_slots = NULL;
        s_keep = NULL;
        return;
    }
    s_view = NULL;
    s_quit = 0;
    s_focus = 0;
    s_bg_want = s_bg_index = -1;
    s_cov_want = s_cov_index = -1;
    s_cov_done = 0;
    s_cov_tex = NULL;
    memset(s_cov_pool, 0, sizeof(s_cov_pool));
    s_cov_pool_epoch++;
    s_bg_done = 0;
    s_bg_tex = s_bg_logo = NULL;
    s_view_lock = sceKernelCreateSema("psp5_lview", 0, 1, 1, NULL);
    /* lägre prioritet (högre siffra) än huvudtråden så att animationerna går först */
    s_thread = sceKernelCreateThread("psp5_loader", loader_thread, 0x30, 0x10000, PSP_THREAD_ATTR_USER, NULL);
    if (s_thread >= 0 && sceKernelStartThread(s_thread, 0, NULL) < 0) {
        sceKernelDeleteThread(s_thread);
        s_thread = -1;
    }
}

void loader_stop(void)
{
    if (s_thread >= 0) {
        s_quit = 1;
        sceKernelWaitThreadEnd(s_thread, NULL);
        sceKernelDeleteThread(s_thread);
        s_thread = -1;
    }
    if (s_view_lock >= 0) {
        sceKernelDeleteSema(s_view_lock);
        s_view_lock = -1;
    }
    if (s_slots) {
        for (int i = 0; i < s_list->count; i++)
            tex_free(s_slots[i].tex);
        free(s_slots);
        s_slots = NULL;
    }
    free(s_keep);
    s_keep = NULL;
    s_view = NULL;
    if (s_bg_done) {
        tex_free(s_bg_tex);
        tex_free(s_bg_logo);
    }
    s_bg_tex = s_bg_logo = NULL;
    s_bg_done = 0;
    if (s_cov_done)
        tex_free(s_cov_tex);
    s_cov_tex = NULL;
    s_cov_done = 0;
    for (int i = 0; i < COVER_POOL_CAP; i++)
        tex_free(s_cov_pool[i].tex);
    memset(s_cov_pool, 0, sizeof(s_cov_pool));
}

void loader_set_view(const LoaderView *view)
{
    if (s_view_lock >= 0)
        sceKernelWaitSema(s_view_lock, 1, NULL);
    s_view = view;
    __sync_synchronize();
    if (s_view_lock >= 0)
        sceKernelSignalSema(s_view_lock, 1);
}

void loader_focus(int view_pos)
{
    const LoaderView *v = s_view;
    s_focus = view_pos;
    if (!v || !v->idx || !s_slots || !s_keep)
        return;

    memset(s_keep, 0, (size_t)s_list->count);
    for (int p = view_pos - KEEP_RANGE; p <= view_pos + KEEP_RANGE; p++)
        if (p >= 0 && p < v->count && v->idx[p] >= 0 && v->idx[p] < s_list->count)
            s_keep[v->idx[p]] = 1;

    for (int i = 0; i < s_list->count; i++) {
        IconSlot *s = &s_slots[i];
        if (!s_keep[i] && (s->state == SLOT_READY || s->state == SLOT_MISSING)) {
            tex_free(s->tex);
            s->tex = NULL;
            __sync_synchronize();
            s->state = SLOT_EMPTY;
        }
    }
}

IconSlot *loader_icon(int list_index)
{
    if (!s_slots || list_index < 0 || list_index >= s_list->count)
        return NULL;
    return &s_slots[list_index];
}

void loader_request_bg(int list_index)
{
    s_bg_want = list_index;
}

int loader_take_bg(int *list_index, Texture **tex, Texture **logo)
{
    if (!s_bg_done)
        return 0;
    __sync_synchronize();
    *list_index = s_bg_index;
    *tex = s_bg_tex;
    *logo = s_bg_logo;
    s_bg_tex = s_bg_logo = NULL;
    /* önskemålet är uppfyllt. Kastar UI:t bilden (markeringen hann flytta) frågar det igen
     * när det vill ha den – tidigare blev en sådan bild aldrig laddad igen. Nollas före
     * s_bg_done, så att tråden inte hinner läsa det gamla önskemålet en gång till. */
    if (s_bg_want == s_bg_index)
        s_bg_want = -1;
    __sync_synchronize();
    s_bg_done = 0;
    return 1;
}

void loader_request_cover(int track)
{
    s_cov_want = track;
}

int loader_take_cover(int *track, Texture **tex)
{
    if (!s_cov_done)
        return 0;
    __sync_synchronize();
    *track = s_cov_index;
    *tex = s_cov_tex;
    s_cov_tex = NULL;
    if (s_cov_want == s_cov_index) /* uppfyllt – se loader_take_bg */
        s_cov_want = -1;
    __sync_synchronize();
    s_cov_done = 0;
    return 1;
}

Texture *loader_cover_get(int track, int gen, u32 stamp, float dt, float *shown_out)
{
    if (shown_out)
        *shown_out = 0.0f;
    if (track < 0 || s_thread < 0)
        return NULL;
    u32 ep = s_cov_pool_epoch;
    for (int i = 0; i < COVER_POOL_CAP; i++) {
        CoverSlot *s = &s_cov_pool[i];
        if (s->state != SLOT_EMPTY && s->epoch == ep && s->track == track && s->gen == gen) {
            s->last_used = stamp;
            if (s->state == SLOT_READY && s->tex) {
                if (dt > 0.0f && s->fade_stamp != stamp) {
                    s->fade_stamp = stamp;
                    s->shown += dt * 6.0f;
                    if (s->shown > 1.0f)
                        s->shown = 1.0f;
                }
                if (shown_out)
                    *shown_out = s->shown;
                return s->tex;
            }
            return NULL;
        }
    }
    int victim = -1;
    for (int i = 0; i < COVER_POOL_CAP; i++) {
        if (s_cov_pool[i].state == SLOT_EMPTY) {
            victim = i;
            break;
        }
    }
    if (victim < 0) {
        u32 oldest = 0xFFFFFFFFu;
        for (int i = 0; i < COVER_POOL_CAP; i++) {
            int st = s_cov_pool[i].state;
            if ((st == SLOT_READY || st == SLOT_MISSING) && s_cov_pool[i].last_used <= oldest) {
                oldest = s_cov_pool[i].last_used;
                victim = i;
            }
        }
    }
    if (victim < 0)
        return NULL;
    CoverSlot *v = &s_cov_pool[victim];
    tex_free(v->tex);
    v->tex = NULL;
    v->track = track;
    v->gen = gen;
    v->epoch = ep;
    v->last_used = stamp;
    v->fade_stamp = stamp;
    v->shown = 0.0f;
    __sync_synchronize();
    v->state = SLOT_QUEUED;
    return NULL;
}

void loader_cover_clear(void)
{
    s_cov_pool_epoch++;
    __sync_synchronize();
    for (int i = 0; i < COVER_POOL_CAP; i++) {
        int st = s_cov_pool[i].state;
        if (st == SLOT_READY || st == SLOT_MISSING) {
            tex_free(s_cov_pool[i].tex);
            s_cov_pool[i].tex = NULL;
            s_cov_pool[i].state = SLOT_EMPTY;
        }
    }
}
