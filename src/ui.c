/* psp5 – made by 08Weber */
/* psp5:s utseende: valt spels bild över hela skärmen, en rad kort högst upp
 * där valt kort är stort med tunn ljus ram, flikar för spel/appar/bibliotek
 * (biblioteket visar allt i ett rutnät),
 * neutral ljus typografi och mjuka animationer. All grafik ritas här. */
#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <psprtc.h>
#include <psputility.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ui.h"
#include "art.h"
#include "image.h"
#include "config.h"
#include "preview.h"
#include "sound.h"
#include "lang.h"
#include "music.h"
#include "system.h"
#include "theme.h"
#include "osd.h"
#include "testrun.h"
#include "datetime.h"
#include "settings.h" /* SA_* för Control Center */
#include "boot.h"      /* psp5-loggan */
#include "icons.h"     /* sök- och inställningsikonerna */
#include "iso.h"       /* UMD Video-ISO:er i Videor */
#include "umd.h"
#include "arkcfg.h"
#include "video/popup.h"

/* layout (480×272) */
#define MARGIN     24.0f
#define ROW_Y      38.0f   /* kortradens överkant */
#define BIG_W      112.0f
#define BIG_H      62.0f
#define SMALL_W    60.0f
#define SMALL_H    33.0f
#define GAP        6.0f
#define SMALL_X    (MARGIN + BIG_W + 10)  /* första lilla kortet */
#define STEP       (SMALL_W + GAP)
#define BIG_R      9.0f
#define LABEL_Y    (ROW_Y + SMALL_H + 26) /* titeln under de små korten */

/* biblioteket: rutnät med 4 kolumner */
#define LIB_MARGIN 16.0f
#define GRID_COLS  4
#define GRID_GAP   7.0f
#define GRID_Y     72.0f   /* första radens överkant */
#define CELL_W     ((SCREEN_W - 2 * LIB_MARGIN - (GRID_COLS - 1) * GRID_GAP) / GRID_COLS)
#define CELL_H     (CELL_W * 80.0f / 144.0f) /* ikonernas format */
#define ROW_STEP   (CELL_H + 10.0f)
#define GRID_ROWS  2       /* hela rader som syns med de större korten */
#define FOOTER_Y   242.0f  /* dockad fotlist längst ner (delas av alla skärmar) */
#define GRID_BOTTOM FOOTER_Y /* rutnätet klipps här, ovanför fotlisten */

/* bilder/videor: lista till vänster, förhandsvisning till höger */
#define MLIST_Y       54.0f
#define MROW_H        25.0f
#define MROWS         7
#define PANEL_X       274.0f

/* bilder: mappkortsrutnät */
#define PGRID_COLS     4
#define PGRID_VIS_ROWS 2
#define PGRID_X        18.0f
#define PGRID_Y        58.0f
#define PGRID_CARD_W   100.0f
#define PGRID_CARD_H   62.0f
#define PGRID_GAP_X    14.0f
#define PGRID_ROW_H    90.0f

/* musik: låtlista / album- & mapprutnät till vänster, "spelas nu" till höger */
#define MUSIC_LIST_X   12.0f
#define MUSIC_LIST_Y   36.0f
#define MUSIC_LIST_W   232.0f
#define MUSIC_PANEL_X  256.0f
#define MUSIC_PANEL_H  204.0f
#define MTRACK_Y       58.0f
#define MTRACK_ROW_H   30.0f
#define MTRACK_ROWS    6
#define MGRID_COLS     3
#define MGRID_VIS_ROWS 2
#define MGRID_X        18.0f
#define MGRID_Y        58.0f
#define MGRID_TILE     62.0f
#define MGRID_GAP_X    16.0f
#define MGRID_ROW_H    91.0f

#define BG_DELAY   0.18f /* stå still så här länge innan bakgrunden laddas */
#define BG_FADE    3.5f  /* övertoningshastighet (1/s) */
#define LAUNCH_LEN 0.45f
#define PREVIEW_DELAY 0.9f /* stå still så här länge innan spelets video och musik startar */
#define SEEK_HOLD  0.35f /* så länge ← / → hålls innan musiken spolar */

#define CLEAR_COLOR RGBA(10, 10, 14, 255)
#define TEXT_MAIN   RGBA(242, 242, 246, 255)
#define TEXT_DIM    RGBA(165, 168, 178, 255)
#define LIGHT       RGBA(238, 238, 242, 255)
#define DARK        RGBA(18, 18, 22, 255)

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
/* bildfrekvensoberoende utjämning mot målet */
static float approach(float cur, float target, float speed, float dt)
{
    if (g_reduce_motion)
        return target;
    return lerpf(cur, target, 1.0f - expf(-speed * dt));
}
static u32 with_alpha(u32 c, float a)
{
    return COLOR_ALPHA(c, (int)(((c >> 24) & 0xFF) * clampf(a, 0, 1)));
}

/* --- senast spelat, egen ordning och fästa spel ---
 * <data>/played.txt (senast spelat först), order.txt (egen ordning, Flytta) och pins.txt: en nyckel
 * (entry_cover_key) per rad.
 * I minnet ligger de i s_meta, parallellt med spellistan. */

typedef struct {
    u32 played; /* högre = spelat senare, 0 = aldrig */
    int rank;   /* plats i egen ordning (1 = först), 0 = ingen */
    u8 pinned;
    u8 tab_override; /* 0 = automatic, 1 = Apps, 2 = Games */
} Meta;

static Meta *s_meta;
static int s_meta_n;
static u32 s_played_max;
static u32 s_list_gen = 1;
static const EntryList *s_search_list_cached;
#define MAX_PLAYED 200 /* så många rader sparas i played.txt */

static Meta *meta(int i)
{
    static Meta none;
    return s_meta && i >= 0 && i < s_meta_n ? &s_meta[i] : &none;
}

static u32 key_hash(const char *s)
{
    u32 h = 2166136261u;
    while (*s)
        h = (h ^ (u8)*s++) * 16777619u;
    return h;
}

typedef struct { u32 h; int i; } KeyRef;
static int cmp_ref(const void *a, const void *b)
{
    u32 x = ((const KeyRef *)a)->h, y = ((const KeyRef *)b)->h;
    return x < y ? -1 : x > y;
}

/* Läser <data>/<name> och anropar fn(listindex, rad, antal rader) för varje post med radens
 * nyckel. Nycklarna slås upp via en sorterad hashtabell – listan kan ha tusen spel. */
static void keyfile_apply(const EntryList *l, const char *name, void (*fn)(int i, int line, int lines))
{
    char path[64], key[80];
    snprintf(path, sizeof(path), "%s/%s", g_data_dir, name);
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return;
    int size = sceIoLseek32(fd, 0, PSP_SEEK_END);
    sceIoLseek32(fd, 0, PSP_SEEK_SET);
    char *buf = size > 0 && size < 256 * 1024 ? malloc(size + 1) : NULL;
    int n = buf ? sceIoRead(fd, buf, size) : -1;
    sceIoClose(fd);
    KeyRef *refs = n > 0 && l->count ? malloc(l->count * sizeof(KeyRef)) : NULL;
    if (!refs) {
        free(buf);
        return;
    }
    buf[n] = 0;
    for (int i = 0; i < l->count; i++) {
        entry_cover_key(&l->items[i], key, sizeof(key));
        refs[i] = (KeyRef){ key_hash(key), i };
    }
    qsort(refs, l->count, sizeof(KeyRef), cmp_ref);
    int lines = 0;
    for (char *p = buf; *p; p++)
        lines += *p == '\n';
    int line = 0;
    for (char *p = buf; *p; line++) {
        char *end = strchr(p, '\n');
        if (end)
            *end = 0;
        int len = strlen(p);
        if (len && p[len - 1] == '\r')
            p[len - 1] = 0;
        u32 h = key_hash(p);
        int lo = 0, hi = l->count;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (refs[mid].h < h)
                lo = mid + 1;
            else
                hi = mid;
        }
        for (; *p && lo < l->count && refs[lo].h == h; lo++) {
            entry_cover_key(&l->items[refs[lo].i], key, sizeof(key));
            if (!strcmp(key, p))
                fn(refs[lo].i, line, lines);
        }
        if (!end)
            break;
        p = end + 1;
    }
    free(refs);
    free(buf);
}

/* Samma nyckel kan finnas flera gånger (ISO och CSO av samma spel): första raden gäller */
static void set_played(int i, int line, int lines)
{
    if ((u32)(lines - line) > s_meta[i].played)
        s_meta[i].played = lines - line;
    if (s_meta[i].played > s_played_max)
        s_played_max = s_meta[i].played;
}
static void set_rank(int i, int line, int lines)
{
    if (!s_meta[i].rank)
        s_meta[i].rank = line + 1;
}
static void set_pinned(int i, int line, int lines) { s_meta[i].pinned = 1; }

static void tab_meta_load(const EntryList *l)
{
    char path[96];
    snprintf(path, sizeof(path), "%s/tabs.txt", g_data_dir);
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return;
    int size = sceIoLseek32(fd, 0, PSP_SEEK_END);
    sceIoLseek32(fd, 0, PSP_SEEK_SET);
    char *buf = size > 0 && size <= 2 * 1024 * 1024 ? malloc(size + 1) : NULL;
    int n = buf ? sceIoRead(fd, buf, size) : -1;
    sceIoClose(fd);
    KeyRef *refs = n > 0 && l->count ? malloc(l->count * sizeof(KeyRef)) : NULL;
    if (!buf || n <= 0 || (l->count && !refs)) {
        free(refs);
        free(buf);
        return;
    }
    buf[n] = 0;
    for (int i = 0; i < l->count; i++)
        refs[i] = (KeyRef){ key_hash(l->items[i].path), i };
    if (l->count > 1)
        qsort(refs, l->count, sizeof(KeyRef), cmp_ref);
    for (char *p = buf; *p;) {
        char *end = strchr(p, '\n');
        if (end)
            *end = 0;
        int len = strlen(p);
        if (len && p[len - 1] == '\r')
            p[len - 1] = 0;
        if ((p[0] == 'A' || p[0] == 'G') && p[1] == '|') {
            char *key = p + 2;
            u32 h = key_hash(key);
            int lo = 0, hi = l->count;
            while (lo < hi) {
                int mid = (lo + hi) / 2;
                if (refs[mid].h < h)
                    lo = mid + 1;
                else
                    hi = mid;
            }
            for (; lo < l->count && refs[lo].h == h; lo++)
                if (!strcmp(l->items[refs[lo].i].path, key))
                    s_meta[refs[lo].i].tab_override = p[0] == 'A' ? 1 : 2;
        }
        if (!end)
            break;
        p = end + 1;
    }
    free(refs);
    free(buf);
}

static int tab_meta_save(const EntryList *l)
{
    int count = 0;
    for (int i = 0; i < l->count; i++)
        count += s_meta[i].tab_override != 0;
    size_t cap = (size_t)count * (sizeof(l->items[0].path) + 3) + 1;
    char *buf = malloc(cap);
    if (!buf)
        return 0;
    size_t len = 0;
    for (int i = 0; i < l->count; i++) {
        if (!s_meta[i].tab_override)
            continue;
        int n = snprintf(buf + len, cap - len, "%c|%s\n",
                         s_meta[i].tab_override == 1 ? 'A' : 'G', l->items[i].path);
        if (n < 0 || (size_t)n >= cap - len) {
            free(buf);
            return 0;
        }
        len += (size_t)n;
    }
    char path[96];
    snprintf(path, sizeof(path), "%s/tabs.txt", g_data_dir);
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    int ok = fd >= 0;
    if (ok) {
        ok = sceIoWrite(fd, buf, len) == (int)len;
        sceIoClose(fd);
    }
    free(buf);
    return ok;
}

static void meta_load(const EntryList *l)
{
    free(s_meta);
    s_meta = calloc(l->count ? l->count : 1, sizeof(Meta));
    s_meta_n = s_meta ? l->count : 0;
    s_played_max = 0;
    if (!s_meta)
        return;
    keyfile_apply(l, "played.txt", set_played);
    keyfile_apply(l, "order.txt", set_rank);
    keyfile_apply(l, "pins.txt", set_pinned);
    tab_meta_load(l);
}

/* Skriver nycklarna för listindexen idx[0..n) till <data>/<name>, en per rad */
static void keyfile_write(const EntryList *l, const char *name, const int *idx, int n)
{
    /* allt i en buffert och en enda skrivning – tusen små skrivningar gav ett märkbart häng */
    char path[64], *buf = malloc(n * 80 + 1);
    if (!buf)
        return;
    int len = 0;
    for (int k = 0; k < n; k++) {
        entry_cover_key(&l->items[idx[k]], buf + len, 79);
        len += strlen(buf + len);
        buf[len++] = '\n';
    }
    snprintf(path, sizeof(path), "%s/%s", g_data_dir, name);
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, buf, len);
        sceIoClose(fd);
    }
    free(buf);
}

static int cmp_played_desc(const void *a, const void *b)
{
    u32 x = s_meta[*(const int *)a].played, y = s_meta[*(const int *)b].played;
    return x > y ? -1 : x < y;
}
static int cmp_rank(const void *a, const void *b)
{
    int x = s_meta[*(const int *)a].rank, y = s_meta[*(const int *)b].rank;
    return x != y ? x - y : *(const int *)a - *(const int *)b;
}

/* Sparar played.txt, order.txt eller pins.txt ur s_meta. UMD-skivan sparas aldrig. */
enum { META_PLAYED, META_ORDER, META_PINS };
static void meta_save(const EntryList *l, int which)
{
    int *idx = s_meta ? malloc((l->count ? l->count : 1) * sizeof(int)) : NULL;
    if (!idx)
        return;
    int n = 0;
    for (int i = 0; i < l->count; i++) {
        const Meta *m = &s_meta[i];
        if (l->items[i].type != ENTRY_UMD &&
            (which == META_PLAYED ? m->played > 0 : which == META_ORDER ? m->rank > 0 : m->pinned))
            idx[n++] = i;
    }
    if (which == META_PLAYED) {
        qsort(idx, n, sizeof(int), cmp_played_desc);
        if (n > MAX_PLAYED)
            n = MAX_PLAYED;
    } else if (which == META_ORDER) {
        qsort(idx, n, sizeof(int), cmp_rank);
    }
    keyfile_write(l, which == META_PLAYED ? "played.txt" : which == META_ORDER ? "order.txt" : "pins.txt", idx, n);
    free(idx);
}

/* --- kategorier --- */

#define MAX_CATS 64
static char s_cat_name[MAX_CATS][40]; /* mappnamnet, t.ex. "g_GBA" */
static char s_cat_dir[MAX_CATS][96];  /* mappen (för bg.png), t.ex. "ms0:/PSP/GAME/g_GBA" */
static int s_ncat;
static int s_cat_n[TAB_COUNT][MAX_CATS + 1]; /* antal kort per flik och kategori, [t][0] = alla (även de i kategorier) */
static int s_pick[MAX_CATS + 1], s_npick;    /* raderna i väljaren: 0 = alla, annars kategori */

/* 1-baserat index för postens kategori, 0 = ingen */
static int cat_of(const Entry *e)
{
    for (int c = 0; e->category[0] && c < s_ncat; c++)
        if (!strcasecmp(s_cat_name[c], e->category))
            return c + 1;
    return 0;
}

static void collect_cats(const EntryList *l)
{
    s_ncat = 0;
    for (int i = 0; i < l->count; i++) {
        const Entry *e = &l->items[i];
        if (!e->category[0] || cat_of(e) || s_ncat >= MAX_CATS)
            continue;
        snprintf(s_cat_name[s_ncat], sizeof(s_cat_name[0]), "%s", e->category);
        /* mappen = sökvägen fram till "/<kategori>/" */
        char key[44];
        snprintf(key, sizeof(key), "/%s/", e->category);
        const char *p = strstr(e->path, key);
        snprintf(s_cat_dir[s_ncat], sizeof(s_cat_dir[0]), "%.*s", p ? (int)(p - e->path) + (int)strlen(key) - 1 : 0,
                 e->path);
        s_ncat++;
    }
}

/* Visningsnamn: utan prefixen g_, s_ och CAT_ (Game Categories), _ blir mellanslag */
static const char *cat_title(int c)
{
    static char buf[40];
    if (c <= 0 || c > s_ncat)
        return L(S_ALL);
    const char *s = s_cat_name[c - 1];
    if (!strncasecmp(s, "CAT_", 4))
        s += 4;
    else if (!strncasecmp(s, "g_", 2) || !strncasecmp(s, "s_", 2))
        s += 2;
    snprintf(buf, sizeof(buf), "%s", s);
    for (char *p = buf; *p; p++)
        if (*p == '_')
            *p = ' ';
    return buf;
}

static const LoaderView *view(const Ui *ui)
{
    return &ui->views[ui->tab];
}

int ui_selected(const Ui *ui)
{
    if (ui->tab == TAB_SEARCH)
        return ui->search_launch_idx;
    if (ui->tab >= TAB_MUSIC)
        return -1;
    const LoaderView *v = view(ui);
    int sel = ui->sel[ui->tab];
    return v->count && sel >= 0 && sel < v->count ? v->idx[sel] : -1;
}

static Texture *s_wall;   /* egen bakgrundsbild (Inställningar → Tema), NULL = temats */
static char s_wall_for[sizeof(g_wallpaper)] = "\1"; /* filen s_wall laddades från, "\1" = ingen */
static Texture *s_mask_tex[UI_ICON_COUNT];
static Texture *s_search_tex;
static Texture *s_tab_tex[4];
static Texture *s_shld_plate_tex, *s_shld_l_tex, *s_shld_r_tex;
static Texture *s_ps_logo_tex;

/* biblioteket sorteras efter namn eller efter när filen lades till – UMD-skivan alltid först */
static const EntryList *s_sort_list;
static int cmp_name(const void *a, const void *b)
{
    const Entry *x = &s_sort_list->items[*(const int *)a], *y = &s_sort_list->items[*(const int *)b];
    if ((x->type == ENTRY_UMD) != (y->type == ENTRY_UMD))
        return x->type == ENTRY_UMD ? -1 : 1;
    int c = strcasecmp(x->title, y->title);
    return c ? c : *(const int *)a - *(const int *)b;
}
static int cmp_recent(const void *a, const void *b)
{
    const Entry *x = &s_sort_list->items[*(const int *)a], *y = &s_sort_list->items[*(const int *)b];
    if ((x->type == ENTRY_UMD) != (y->type == ENTRY_UMD))
        return x->type == ENTRY_UMD ? -1 : 1;
    if (x->file_time != y->file_time)
        return x->file_time > y->file_time ? -1 : 1;
    return cmp_name(a, b);
}

/* Spel-raden: UMD-skivan, fästa spel, sedan senast spelat. Aldrig spelade: nyaste mappen först
 * (som XMB). Lika: listans ordning (A–Ö). Flyttade kort (egen ordning) går före: bland fästa
 * alltid, bland ofästa bara när raden visar alla spel – annars styr senast spelat. */
#define RECENT_GAMES 8 /* ofästa spel i raden – resten finns i Spelbiblioteket */
static int cmp_row(const void *a, const void *b)
{
    int ia = *(const int *)a, ib = *(const int *)b;
    const Entry *x = &s_sort_list->items[ia], *y = &s_sort_list->items[ib];
    const Meta *mx = meta(ia), *my = meta(ib);
    if ((x->type == ENTRY_UMD) != (y->type == ENTRY_UMD))
        return x->type == ENTRY_UMD ? -1 : 1;
    if (mx->pinned != my->pinned)
        return mx->pinned ? -1 : 1;
    if ((mx->tab_override != 0) != (my->tab_override != 0))
        return mx->tab_override ? -1 : 1;
    if ((mx->pinned || g_all_games) && mx->rank != my->rank) /* utan plats (nya spel) sist */
        return (u32)(mx->rank - 1) < (u32)(my->rank - 1) ? -1 : 1;
    if (mx->played != my->played)
        return mx->played > my->played ? -1 : 1;
    if (x->sort_time != y->sort_time)
        return x->sort_time > y->sort_time ? -1 : 1;
    return ia - ib;
}

static void sort_library(Ui *ui)
{
    LoaderView *v = &ui->views[TAB_LIBRARY];
    if (!v->idx || v->count < 2)
        return;
    s_sort_list = ui->list;
    qsort(v->idx, v->count, sizeof(int), ui->lib_sort ? cmp_recent : cmp_name);
}

/* Samma spel en gång till (samma spel-ID och titel, t.ex. både ISO och CSO, eller i två
 * mappar)? Listan är sorterad på titel, så kopiorna ligger intill varandra. UMD-skivan
 * räknas inte – den ska synas även om spelet också finns som ISO. */
static int is_dupe(const EntryList *l, int i)
{
    const Entry *e = &l->items[i];
    if (!g_hide_dupes || e->type == ENTRY_UMD || !e->game_id[0])
        return 0;
    for (int j = i - 1; j >= 0 && !strcasecmp(l->items[j].title, e->title); j--)
        if (l->items[j].type != ENTRY_UMD && !strcmp(l->items[j].title, e->title) &&
            !strcmp(l->items[j].game_id, e->game_id))
            return 1;
    return 0;
}

static int is_app_entry(const Entry *e, int index)
{
    if (e->type == ENTRY_UMD)
        return 0;
    if (s_meta && index >= 0 && index < s_meta_n) {
        if (s_meta[index].tab_override == 1)
            return 1;
        if (s_meta[index].tab_override == 2)
            return 0;
    }
    if (!strncasecmp(e->category, "s_", 2))
        return 1;
    if (!strncasecmp(e->category, "g_", 2))
        return 0;
    return e->type == ENTRY_HOMEBREW;
}

static void finalize_row_view(Ui *ui, int tab)
{
    LoaderView *v = &ui->views[tab];
    if (!v->idx)
        return;
    qsort(v->idx, v->count, sizeof(int), cmp_row);
    int keep = 0; /* skivan, fästa och manuellt flyttade kort står alltid kvar */
    while (keep < v->count && (ui->list->items[v->idx[keep]].type == ENTRY_UMD || meta(v->idx[keep])->pinned ||
                               meta(v->idx[keep])->tab_override))
        keep++;
    /* i en vald kategori syns alla dess kort – gränsen gäller bara "Alla" (issue #39) */
    if (!g_all_games && !ui->cat[tab] && v->count > keep + RECENT_GAMES)
        v->count = keep + RECENT_GAMES;
}

static void build_views(Ui *ui)
{
    collect_cats(ui->list);
    memset(s_cat_n, 0, sizeof(s_cat_n));
    for (int i = 0; i < ui->list->count; i++) {
        if (is_dupe(ui->list, i))
            continue;
        const Entry *e = &ui->list->items[i];
        int c = cat_of(e);
        int primary = is_app_entry(e, i) ? TAB_APPS : TAB_GAMES;
        s_cat_n[primary][c]++;
        s_cat_n[TAB_LIBRARY][c]++;
        if (c) { /* "Alla" räknar även korten i kategorierna (issue #39) */
            s_cat_n[primary][0]++;
            s_cat_n[TAB_LIBRARY][0]++;
        }
    }
    for (int t = 0; t < TAB_COUNT; t++) {
        ui->views[t].idx = malloc((ui->list->count ? ui->list->count : 1) * sizeof(int));
        ui->views[t].count = 0;
        if (ui->cat[t] < 0 || ui->cat[t] > s_ncat || !s_cat_n[t][ui->cat[t]])
            ui->cat[t] = 0; /* kategorin är tom eller borta */
    }
    for (int i = 0; i < ui->list->count; i++) {
        if (is_dupe(ui->list, i))
            continue;
        const Entry *e = &ui->list->items[i];
        int c = cat_of(e);
        int primary = is_app_entry(e, i) ? TAB_APPS : TAB_GAMES;
        LoaderView *pv = &ui->views[primary];
        /* UMD-skivan syns i alla spelkategorier; appar filtreras till TAB_APPS och alla ligger i Bibliotek */
        if (pv->idx && (!ui->cat[primary] || c == ui->cat[primary] || e->type == ENTRY_UMD))
            pv->idx[pv->count++] = i;
        LoaderView *lib = &ui->views[TAB_LIBRARY];
        if (lib->idx && (!ui->cat[TAB_LIBRARY] || c == ui->cat[TAB_LIBRARY] || e->type == ENTRY_UMD))
            lib->idx[lib->count++] = i;
    }
    s_sort_list = ui->list;
    finalize_row_view(ui, TAB_GAMES);
    finalize_row_view(ui, TAB_APPS);
    sort_library(ui);
}

/* Bibliotekets sortering (□-menyn): byt men behåll markeringen på samma spel */
static void toggle_sort(Ui *ui)
{
    LoaderView *v = &ui->views[TAB_LIBRARY];
    int chosen = ui_selected(ui);
    ui->lib_sort ^= 1;
    sort_library(ui);
    for (int p = 0; p < v->count; p++)
        if (v->idx[p] == chosen)
            ui->sel[TAB_LIBRARY] = p;
    ui->tab_anim = g_reduce_motion ? 1.0f : 0.4f;
    ui->lib_label_for = -2;
    sound_play(SND_TOGGLE);
}

static float row_entry_offset(int tab, int intro)
{
    if (g_reduce_motion)
        return 0.0f;
    if (tab == TAB_GAMES || tab == TAB_APPS)
        return intro ? -0.75f : -0.45f;
    return intro ? 1.5f : 0.7f;
}

static int top_nav_group(int tab)
{
    if (tab == TAB_GAMES) return 0;
    if (tab == TAB_APPS) return 1;
    if (tab == TAB_LIBRARY) return 2;
    if (tab == TAB_MEDIA || tab == TAB_MUSIC || tab == TAB_PICTURES || tab == TAB_VIDEO) return 3;
    return -1;
}

static int top_group_visible(int group)
{
    if (group == 0) return 1; /* Games is always shown */
    if (group == 1) return g_tab_apps != 0;
    if (group == 2) return g_tab_library != 0;
    if (group == 3) return g_tab_media != 0;
    return 0;
}

static int media_visible_kinds(int out[3])
{
    int n = 0;
    if (g_media_music)    out[n++] = 0;
    if (g_media_pictures) out[n++] = 1;
    if (g_media_videos)   out[n++] = 2;
    if (!n)               out[n++] = 0;
    return n;
}

static int media_kind_for_sel(int sel)
{
    int kinds[3];
    int n = media_visible_kinds(kinds);
    if (sel < 0) sel = 0;
    if (sel >= n) sel = n - 1;
    return kinds[sel];
}

static int media_sel_for_kind(int kind)
{
    int kinds[3];
    int n = media_visible_kinds(kinds);
    for (int i = 0; i < n; i++)
        if (kinds[i] == kind)
            return i;
    return 0;
}

static int tab_visible(int tab)
{
    if (tab == TAB_MUSIC)    return g_tab_media && g_media_music;
    if (tab == TAB_PICTURES) return g_tab_media && g_media_pictures;
    if (tab == TAB_VIDEO)    return g_tab_media && g_media_videos;
    int g = top_nav_group(tab);
    return g < 0 || top_group_visible(g);
}

static int row_has_library_card(int tab, int count)
{
    return (tab == TAB_GAMES || tab == TAB_APPS) && g_tab_library && count > 0;
}

static void pic_clear_tex(Ui *ui);

static void switch_tab(Ui *ui, int tab)
{
    if (tab == ui->tab || tab < 0 || tab >= TAB_COUNT)
        return;
    if (tab == TAB_SEARCH) /* ○ i sökningen går tillbaka hit */
        ui->search_from = ui->tab;
    if (tab == TAB_MEDIA) {
        int kinds[3];
        int nm = media_visible_kinds(kinds);
        if (ui->tab == TAB_MUSIC)
            ui->sel[TAB_MEDIA] = media_sel_for_kind(0);
        else if (ui->tab == TAB_PICTURES)
            ui->sel[TAB_MEDIA] = media_sel_for_kind(1);
        else if (ui->tab == TAB_VIDEO)
            ui->sel[TAB_MEDIA] = media_sel_for_kind(2);
        if (ui->sel[TAB_MEDIA] >= nm)
            ui->sel[TAB_MEDIA] = nm - 1;
    }
    if (ui->tab == TAB_PICTURES && tab != TAB_PICTURES) {
        pic_clear_tex(ui);
        ui->pic_folder = -1;
        ui->pic_folder_path[0] = 0;
    }
    if (ui->tab == TAB_VIDEO && tab != TAB_VIDEO) {
        tex_free(ui->vid_thumb);
        ui->vid_thumb = NULL;
        ui->vid_thumb_for = -1;
    }
    ui->tab_prev = ui->tab;
    ui->tab = tab;
    ui->tab_anim = g_reduce_motion ? 1.0f : 0.0f;
    sound_play(SND_SWIPE);
    ui->pos = ui->sel[tab] + row_entry_offset(tab, 0); /* raden glider in mjukt */
    ui->still = 0;
    ui->label_for = -999;
    ui->seek_dir = ui->seeking = 0; /* en hållen pil gäller bara i musikfliken */
    ui->music_panel_focus = 0;
    ui->music_panel_guard = 0;
    ui->music_step_time = 0.0f;
    ui->pic_viewing = 0;
    ui->vid_viewing = 0;
    ui->search_launch_idx = -1;
    if (ui->tab_prev == TAB_MUSIC && tab != TAB_MUSIC)
        loader_cover_clear();
    if (tab < TAB_MUSIC) /* musik- och bildflikarna har inga spelkort – låt ikonerna ligga kvar */
        loader_set_view(view(ui));
}

void ui_set_tab(Ui *ui, int tab)
{
    switch_tab(ui, tab);
}

void ui_ensure_visible_tab(Ui *ui)
{
    if (!g_tab_library) {
        static const int row_tabs[2] = { TAB_GAMES, TAB_APPS };
        for (int k = 0; k < 2; k++) {
            int t = row_tabs[k];
            int cnt = ui->views[t].count;
            if (cnt > 0 && ui->sel[t] >= cnt) {
                ui->sel[t] = cnt - 1;
                if (ui->tab == t) {
                    ui->pos = ui->sel[t];
                    ui->still = 0;
                    ui->label_for = -999;
                }
            }
        }
    }
    {
        int kinds[3];
        int nm = media_visible_kinds(kinds);
        if (ui->sel[TAB_MEDIA] >= nm)
            ui->sel[TAB_MEDIA] = nm - 1;
        if (ui->tab == TAB_MEDIA) {
            ui->pos = ui->sel[TAB_MEDIA];
            ui->still = 0;
            ui->label_for = -999;
        }
    }
    if (!tab_visible(ui->tab)) {
        int fallback = ((ui->tab == TAB_MUSIC || ui->tab == TAB_PICTURES || ui->tab == TAB_VIDEO) && g_tab_media)
                           ? TAB_MEDIA : TAB_GAMES;
        if (ui->tab == TAB_MUSIC)
            loader_cover_clear();
        pic_clear_tex(ui);
        tex_free(ui->vid_thumb);
        ui->vid_thumb = NULL;
        ui->vid_thumb_for = -1;
        ui->tab = fallback;
        ui->tab_prev = fallback;
        ui->tab_anim = 1;
        ui->pos = ui->sel[fallback];
        ui->still = 0;
        ui->label_for = -999;
        ui->seek_dir = ui->seeking = 0;
        ui->music_panel_focus = 0;
        ui->music_panel_guard = 0;
        ui->pic_viewing = 0;
        ui->pic_folder = -1;
        ui->pic_folder_path[0] = 0;
        ui->vid_viewing = 0;
        ui->menu_open = 0;
        ui->cat_open = 0;
        ui->moving = 0;
        if (fallback < TAB_MUSIC)
            loader_set_view(view(ui));
    }
}

/* --- färgton --- */

static void accent_target(u32 avg, float out[3])
{
    float c[3] = { avg & 0xFF, (avg >> 8) & 0xFF, (avg >> 16) & 0xFF };
    float mx = fmaxf(c[0], fmaxf(c[1], c[2])), mn = fminf(c[0], fminf(c[1], c[2]));
    if (mx - mn < 18) {
        out[0] = out[1] = out[2] = 120;
        return;
    }
    for (int k = 0; k < 3; k++)
        out[k] = 60 + (c[k] - mn) / (mx - mn) * 160;
}

/* --- titel --- */

static void utf8_pop(char *s)
{
    int n = strlen(s);
    while (n > 0) {
        n--;
        if (((u8)s[n] & 0xC0) != 0x80)
            break;
    }
    s[n] = 0;
}

static int label_key(const Ui *ui)
{
    if (row_has_library_card(ui->tab, view(ui)->count) && ui->sel[ui->tab] == view(ui)->count)
        return -3; /* Spelbibliotekskortet längst till höger */
    if (ui->tab == TAB_MEDIA)
        return -10 - media_kind_for_sel(ui->sel[TAB_MEDIA]);
    return ui_selected(ui);
}

static void fit_label(Ui *ui)
{
    int key = label_key(ui);
    const float max_w = SCREEN_W - SMALL_X - MARGIN;
    ui->label_for = key;
    ui->label[0] = 0;
    if (key == -3) {
        ui->label_size = 0.78f;
        snprintf(ui->label, sizeof(ui->label), "%s", L(S_TAB_LIBRARY));
        return;
    }
    if (ui->tab == TAB_MEDIA) {
        static const StrId media_names[3] = { S_TAB_MUSIC, S_TAB_PICTURES, S_TAB_VIDEO };
        int m = media_kind_for_sel(ui->sel[TAB_MEDIA]);
        ui->label_size = 0.78f;
        snprintf(ui->label, sizeof(ui->label), "%s", L(media_names[m]));
        return;
    }
    if (key < 0)
        return;
    const char *title = ui->list->items[key].title;
    ui->label_size = 0.78f;
    snprintf(ui->label, sizeof(ui->label), "%s", title);
    while (ui->label_size > 0.62f && text_width(ui->label_size, 0, ui->label) > max_w)
        ui->label_size -= 0.04f;
    if (text_width(ui->label_size, 0, ui->label) > max_w) {
        char buf[sizeof(ui->label)];
        snprintf(buf, sizeof(buf), "%s", title);
        do {
            utf8_pop(buf);
            snprintf(ui->label, sizeof(ui->label), "%s...", buf);
        } while (buf[0] && text_width(ui->label_size, 0, ui->label) > max_w);
    }
}

/* --- livscykel --- */

/* <data>/last.txt: fliken, sedan för Spel, Appar och Bibliotek kategorins mappnamn och valt
 * korts nyckel (entry_cover_key) – en rad var. Efter ett spel öppnar psp5 där man var. */
static void last_path(char *out, int size)
{
    snprintf(out, size, "%s/last.txt", g_data_dir);
}

static void last_save(const Ui *ui)
{
    char buf[512], key[80], path[64];
    int n = snprintf(buf, sizeof(buf), "%d\n", ui->tab);
    for (int t = 0; t < TAB_MUSIC; t++) {
        const LoaderView *v = &ui->views[t];
        key[0] = 0;
        if (v->idx && ui->sel[t] < v->count)
            entry_cover_key(&ui->list->items[v->idx[ui->sel[t]]], key, sizeof(key));
        n += snprintf(buf + n, sizeof(buf) - n, "%s\n%s\n", ui->cat[t] > 0 ? s_cat_name[ui->cat[t] - 1] : "", key);
    }
    last_path(path, sizeof(path));
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, buf, n);
        sceIoClose(fd);
    }
}

/* Läser flik och kategorier till ui och kortens nycklar till keys. 0 = ingen fil. */
static int last_load(Ui *ui, char keys[TAB_MUSIC][80])
{
    char buf[512], path[64], *line[1 + 2 * TAB_MUSIC];
    last_path(path, sizeof(path));
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    int n = sceIoRead(fd, buf, sizeof(buf) - 1);
    sceIoClose(fd);
    buf[n > 0 ? n : 0] = 0;
    int nl = 0;
    for (char *p = buf; nl < 1 + 2 * TAB_MUSIC;) {
        line[nl++] = p;
        char *end = strchr(p, '\n');
        if (!end)
            break;
        *end = 0;
        p = end + 1;
    }
    if (nl < 1 + 2 * TAB_MUSIC)
        return 0;
    ui->tab = clampf(atoi(line[0]), 0, TAB_COUNT - 1);
    for (int t = 0; t < TAB_MUSIC; t++) {
        for (int c = 0; c < s_ncat; c++)
            if (!strcasecmp(s_cat_name[c], line[1 + 2 * t]))
                ui->cat[t] = c + 1;
        snprintf(keys[t], 80, "%s", line[2 + 2 * t]);
    }
    return 1;
}

void ui_init(Ui *ui, const EntryList *list, int confirm_circle, int can_launch)
{
    memset(ui, 0, sizeof(*ui));
    s_list_gen++;
    s_search_list_cached = NULL;
    ui->list = list;
    ui->confirm_circle = confirm_circle;
    ui->can_launch = can_launch;
    ui->launch = -1;
    ui->bg_index = -1;
    ui->label_for = -999;
    ui->lib_label_for = -2;
    ui->cover_for = -2;
    ui->pic_folder = -1;
    ui->pic_tex_for = -1;
    ui->vid_thumb_for = -1;
    ui->search_launch_idx = -1;
    ui->del_idx = -1;
    ui->del_sel = 1;
    ui->intro = g_reduce_motion ? 1.0f : 0.0f;
    ui->tab_anim = 1;
    ui->music_view = 1; /* album/folder cover grid is the default screen in Music */
    ui->accent[0] = ui->accent[1] = ui->accent[2] = 120;
    ui->cat_bg_for = -1;
    collect_cats(list); /* last_load letar kategorierna med namn */
    meta_load(list);    /* fästa spel, senast spelat och egen ordning – före sorteringen */
    char keys[TAB_MUSIC][80] = { "" };
    int had_last = last_load(ui, keys);
    build_views(ui);
    if (!had_last || (ui->tab != TAB_GAMES && ui->tab != TAB_APPS && ui->tab != TAB_LIBRARY && ui->tab != TAB_MEDIA))
        ui->tab = (had_last && (ui->tab == TAB_MUSIC || ui->tab == TAB_PICTURES || ui->tab == TAB_VIDEO))
                      ? TAB_MEDIA : TAB_GAMES;
    if (!tab_visible(ui->tab))
        ui->tab = TAB_GAMES;
    ui->tab_prev = ui->tab;
    char key[80];
    for (int t = 0; t < TAB_MUSIC; t++)
        for (int p = 0; keys[t][0] && p < ui->views[t].count; p++) {
            entry_cover_key(&list->items[ui->views[t].idx[p]], key, sizeof(key));
            if (!strcmp(key, keys[t])) {
                ui->sel[t] = p;
                break;
            }
        }
    ui->pos = (ui->tab >= TAB_MUSIC ? 0 : ui->sel[ui->tab]) + row_entry_offset(ui->tab, 1); /* korten glider in vid start */
    ui->grid_target = ui->sel[TAB_LIBRARY] / GRID_COLS;
    ui->grid_scroll = ui->grid_target;
    loader_set_view(&ui->views[ui->tab >= TAB_MUSIC ? TAB_GAMES : ui->tab]);
}

/* Spellistans index före → efter att första posten tagits bort och/eller lagts till. */
static int remap_index(int i, int removed_front, int added_front)
{
    if (i < 0 || (removed_front && i == 0))
        return -1;
    return i - removed_front + added_front;
}

void ui_relist(Ui *ui, int removed_front, int added_front)
{
    int chosen[TAB_COUNT];
    int old_sel = ui->sel[ui->tab];
    loader_set_view(NULL);
    s_list_gen++;
    s_search_list_cached = NULL;
    if ((removed_front || added_front) && s_meta) { /* s_meta följer listans index */
        Meta *m = calloc(ui->list->count ? ui->list->count : 1, sizeof(Meta));
        for (int i = added_front; m && i < ui->list->count; i++) {
            int old = i - added_front + removed_front;
            if (old >= 0 && old < s_meta_n)
                m[i] = s_meta[old];
        }
        free(s_meta);
        if (m) {
            s_meta = m;
            s_meta_n = ui->list->count;
        } else {
            s_meta = NULL;
            s_meta_n = 0;
        }
    }
    for (int t = 0; t < TAB_COUNT; t++) {
        LoaderView *v = &ui->views[t];
        chosen[t] = -1;
        if (t < TAB_MUSIC && v->count && v->idx && ui->sel[t] < v->count)
            chosen[t] = remap_index(v->idx[ui->sel[t]], removed_front, added_front);
        /* står man först i fliken blir en nyinsatt skiva markerad */
        if (added_front && !ui->moving && (t == TAB_GAMES || t == TAB_LIBRARY) && ui->sel[t] == 0)
            chosen[t] = 0;
        free(v->idx);
        v->idx = NULL;
        v->count = 0;
    }
    build_views(ui);
    for (int t = 0; t < TAB_COUNT; t++) {
        if (t >= TAB_MUSIC)
            continue;
        LoaderView *v = &ui->views[t];
        ui->sel[t] = 0;
        for (int p = 0; p < v->count; p++)
            if (v->idx[p] == chosen[t])
                ui->sel[t] = p;
    }
    if (ui->tab < TAB_MUSIC)
        ui->pos += ui->sel[ui->tab] - old_sel; /* raden står still om samma kort är markerat */
    ui->still = 0;
    ui->bg_index = remap_index(ui->bg_index, removed_front, added_front);
    ui->label_for = -2;
    ui->lib_label_for = -2;
    ui->menu_open = 0; /* kortet menyn gällde kan ha flyttats */
    loader_set_view(&ui->views[ui->tab < TAB_MUSIC ? ui->tab : TAB_GAMES]);
}

void ui_reset_loader_view(const Ui *ui)
{
    if (!ui)
        return;
    int t = ui->tab < TAB_MUSIC ? ui->tab : TAB_GAMES;
    loader_set_view(&ui->views[t]);
    if (ui->views[t].count > 0 && ui->sel[t] >= 0 && ui->sel[t] < ui->views[t].count)
        loader_focus(ui->sel[t]);
}

void ui_relist_removed(Ui *ui, int removed_idx)
{
    int chosen[TAB_COUNT];
    int old_sel[TAB_COUNT];
    loader_set_view(NULL);
    s_list_gen++;
    s_search_list_cached = NULL;
    if (s_meta && removed_idx >= 0 && removed_idx < s_meta_n) {
        if (removed_idx + 1 < s_meta_n)
            memmove(&s_meta[removed_idx], &s_meta[removed_idx + 1],
                    (size_t)(s_meta_n - removed_idx - 1) * sizeof(Meta));
        s_meta_n--;
    }
    for (int t = 0; t < TAB_COUNT; t++) {
        LoaderView *v = &ui->views[t];
        chosen[t] = -1;
        old_sel[t] = ui->sel[t];
        if (t < TAB_MUSIC && v->count && v->idx && ui->sel[t] >= 0 && ui->sel[t] < v->count) {
            int cur = v->idx[ui->sel[t]];
            if (cur != removed_idx)
                chosen[t] = cur > removed_idx ? cur - 1 : cur;
        }
        free(v->idx);
        v->idx = NULL;
        v->count = 0;
    }
    build_views(ui);
    for (int t = 0; t < TAB_MUSIC; t++) {
        LoaderView *v = &ui->views[t];
        int found = -1;
        if (chosen[t] >= 0) {
            for (int p = 0; p < v->count; p++) {
                if (v->idx[p] == chosen[t]) {
                    found = p;
                    break;
                }
            }
        }
        if (found >= 0) {
            ui->sel[t] = found;
        } else if (v->count > 0) {
            int clamped = old_sel[t];
            if (clamped >= v->count)
                clamped = v->count - 1;
            if (clamped < 0)
                clamped = 0;
            ui->sel[t] = clamped;
        } else {
            ui->sel[t] = 0;
        }
    }
    if (ui->tab < TAB_MUSIC)
        ui->pos = (float)ui->sel[ui->tab];
    {
        int lib_cnt = ui->views[TAB_LIBRARY].count;
        int lib_rows = lib_cnt ? (lib_cnt + GRID_COLS - 1) / GRID_COLS : 1;
        int max_top = lib_rows > GRID_ROWS ? lib_rows - GRID_ROWS : 0;
        int cur_row = lib_cnt ? ui->sel[TAB_LIBRARY] / GRID_COLS : 0;
        if (cur_row < ui->grid_target)
            ui->grid_target = cur_row;
        if (cur_row > ui->grid_target + GRID_ROWS - 1)
            ui->grid_target = cur_row - (GRID_ROWS - 1);
        if (ui->grid_target > max_top)
            ui->grid_target = max_top;
        if (ui->grid_target < 0)
            ui->grid_target = 0;
        ui->grid_scroll = (float)ui->grid_target;
    }
    if (ui->bg_index == removed_idx) {
        tex_free(ui->bg_old);
        tex_free(ui->bg_cur);
        tex_free(ui->logo_cur);
        ui->bg_old = ui->bg_cur = ui->logo_cur = NULL;
        ui->bg_index = -1;
        ui->bg_fade = 1.0f;
    } else if (ui->bg_index > removed_idx) {
        ui->bg_index--;
    }
    ui->still = 0;
    ui->label_for = -999;
    ui->lib_label_for = -2;
    ui->menu_open = 0;
    ui->menu_anim = 0.0f;
    ui->del_open = 0;
    ui->del_idx = -1;
    ui->moving = 0;
    ui->search_launch_idx = -1;
    if (s_meta) {
        meta_save(ui->list, META_PINS);
        meta_save(ui->list, META_ORDER);
        meta_save(ui->list, META_PLAYED);
        tab_meta_save(ui->list);
    }
    ui_reset_loader_view(ui);
}

/* □-menyn för valt kort: Fäst, Flytta (i Spel-raden: fästa kort, eller alla när raden visar
 * alla spel – issue #31) och i biblioteket sorteringen */
enum { MI_PIN, MI_MOVE, MI_TAB, MI_SORT, MI_INFO, MI_SAVEDATA, MI_DELETE };

static int has_valid_game_id(const Entry *e)
{
    if (!e || e->type == ENTRY_HOMEBREW || !e->game_id[0])
        return 0;
    int len = 0;
    for (const char *p = e->game_id; *p; p++, len++) {
        unsigned char c = (unsigned char)*p;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return 0;
    }
    return len >= 4;
}

static int menu_items(const Ui *ui, int out[8])
{
    int n = 0;
    int sel = ui_selected(ui);
    if (sel >= 0 && ui->list->items[sel].type == ENTRY_UMD) { /* the disc: only Information (it cannot be pinned or moved) */
        out[n++] = MI_INFO;
        if (has_valid_game_id(&ui->list->items[sel]))
            out[n++] = MI_SAVEDATA;
        return n;
    }
    out[n++] = MI_PIN;
    out[n++] = MI_INFO;
    if ((ui->tab == TAB_GAMES || ui->tab == TAB_APPS) && g_tab_apps && s_meta && sel >= 0)
        out[n++] = MI_TAB;
    if ((ui->tab == TAB_GAMES || ui->tab == TAB_APPS) && s_meta && (g_all_games || meta(ui_selected(ui))->pinned))
        out[n++] = MI_MOVE;
    if (ui->tab == TAB_LIBRARY)
        out[n++] = MI_SORT;
    if (sel >= 0 && has_valid_game_id(&ui->list->items[sel]))
        out[n++] = MI_SAVEDATA;
    if (sel >= 0 && ui->list->items[sel].type == ENTRY_ISO)
        out[n++] = MI_DELETE;
    return n;
}

static int menu_count(const Ui *ui)
{
    int items[8];
    return menu_items(ui, items);
}

static const char *menu_label(const Ui *ui, int k, char *buf, int size)
{
    int items[8];
    if (k >= menu_items(ui, items)) /* menyn tonas ut och har just tappat en rad */
        return "";
    switch (items[k]) {
    case MI_PIN:      return L(meta(ui_selected(ui))->pinned ? S_UNPIN : S_PIN);
    case MI_MOVE:     return L(S_F_MOVE);
    case MI_TAB:
        snprintf(buf, size, "%s: %s", L(S_F_MOVE), L(ui->tab == TAB_APPS ? S_TAB_GAMES : S_TAB_APPS));
        return buf;
    case MI_INFO:     return L(S_INFO);
    case MI_SAVEDATA: return L(S_SAVEDATA);
    case MI_DELETE:   return L(S_F_DELETE);
    }
    snprintf(buf, size, "%s: %s", L(S_SORT), L(ui->lib_sort ? S_SORT_RECENT : S_SORT_NAME));
    return buf;
}

/* Bygger om flikarna; raden glider från där den stod till kortets nya plats */
static void resort(Ui *ui)
{
    float pos = ui->pos;
    ui_relist(ui, 0, 0);
    ui->pos = pos;
}

/* Flytta: ger alla kort en egen, unik plats i den ordning de syns nu, så att inget hoppar */
static void start_arrange(Ui *ui)
{
    int *idx = s_meta ? malloc((s_meta_n ? s_meta_n : 1) * sizeof(int)) : NULL;
    if (!idx) {
        sound_play(SND_ERROR);
        return;
    }
    for (int i = 0; i < s_meta_n; i++)
        idx[i] = i;
    s_sort_list = ui->list;
    qsort(idx, s_meta_n, sizeof(int), cmp_row);
    for (int k = 0; k < s_meta_n; k++) /* ofästa bara när raden visar alla – annars styr senast spelat */
        if (s_meta[idx[k]].pinned || g_all_games)
            s_meta[idx[k]].rank = k + 1;
    free(idx);
    resort(ui);
    ui->moving = 1;
}

static void stop_arrange(Ui *ui)
{
    if (!ui->moving)
        return;
    ui->moving = 0;
    meta_save(ui->list, META_ORDER);
}

static void move_primary_tab(Ui *ui)
{
    int index = ui_selected(ui);
    if (!s_meta || (ui->tab != TAB_GAMES && ui->tab != TAB_APPS) || index < 0 ||
        index >= ui->list->count || ui->list->items[index].type == ENTRY_UMD) {
        sound_play(SND_ERROR);
        return;
    }
    int target = ui->tab == TAB_APPS ? TAB_GAMES : TAB_APPS;
    u8 old = s_meta[index].tab_override;
    s_meta[index].tab_override = target == TAB_APPS ? 1 : 2;
    if (!tab_meta_save(ui->list)) {
        s_meta[index].tab_override = old;
        sound_play(SND_ERROR);
        return;
    }

    ui->menu_open = 0;
    ui->cat[target] = 0; /* show the moved entry even if the destination had a category filter */
    ui_relist(ui, 0, 0);
    LoaderView *v = &ui->views[target];
    for (int p = 0; p < v->count; p++) {
        if (v->idx[p] == index) {
            ui->sel[target] = p;
            break;
        }
    }
    switch_tab(ui, target);
}

/* ← →: byter plats med grannen i raden (bara bland fästa eller bland ofästa) */
static void arrange_step(Ui *ui, int dir)
{
    LoaderView *v = &ui->views[ui->tab];
    int *sel = &ui->sel[ui->tab], nb = *sel + dir;
    if (nb < 0 || nb >= v->count)
        return;
    int a = v->idx[*sel], b = v->idx[nb];
    if (meta(a)->pinned != meta(b)->pinned || ui->list->items[a].type == ENTRY_UMD ||
        ui->list->items[b].type == ENTRY_UMD) {
        if (ui->repeat_held == 0) /* bara första trycket, inte när knappen hålls */
            sound_play(SND_ERROR);
        return;
    }
    int r = meta(a)->rank;
    meta(a)->rank = meta(b)->rank;
    meta(b)->rank = r;
    v->idx[*sel] = b;
    v->idx[nb] = a;
    *sel = nb;
    ui->still = 0;
    sound_play(SND_TILE);
}

static void menu_choose(Ui *ui)
{
    int i = ui_selected(ui), items[8];
    int n = menu_items(ui, items);
    if (ui->menu_sel < 0 || ui->menu_sel >= n)
        return;
    switch (items[ui->menu_sel]) {
    case MI_PIN:
        if (!s_meta) { /* inget minne för listan – då går det inte att fästa */
            sound_play(SND_ERROR);
            break;
        }
        meta(i)->pinned ^= 1;
        meta_save(ui->list, META_PINS);
        ui->menu_open = 0;
        resort(ui);
        sound_play(meta(i)->pinned ? SND_TOGGLE : SND_TOGGLE_OFF);
        break;
    case MI_INFO:
        ui->menu_open = 0;
        ui->want_info = 1; /* ui_update hands UI_INFO to main.c */
        break;
    case MI_SAVEDATA:
        ui->menu_open = 0;
        ui->want_savedata = 1; /* ui_update hands UI_SAVEDATA to main.c */
        break;
    case MI_DELETE: {
        ui->menu_open = 0;
        ui->menu_anim = 0.0f;
        u64 real_size = 0;
        if (i < 0 || i >= ui->list->count || !entry_iso_validate(&ui->list->items[i], &real_size)) {
            ui_toast(ui, L(S_DEL_GAME_FAILED));
            sound_play(SND_ERROR);
            break;
        }
        ui->del_idx = i;
        ui->del_entry = ui->list->items[i];
        ui->del_size = real_size;
        ui->del_sel = 1; /* Cancel focused by default */
        ui->del_anim = 0.0f;
        ui->del_open = 1;
        sound_play(SND_OPEN);
        break;
    }
    case MI_TAB:
        move_primary_tab(ui);
        break;
    case MI_MOVE:
        ui->menu_open = 0;
        start_arrange(ui);
        sound_play(SND_SELECT);
        break;
    case MI_SORT: /* menyn står kvar – nästa tryck nästa sortering */
        toggle_sort(ui);
        break;
    }
}

static void media_free(void);

void ui_video_player_close(Ui *ui)
{
    if (!ui)
        return;
    if (ui->video_player) {
        videoplay_close(ui->video_player);
        ui->video_player = NULL;
        videoplay_flush();
    }
    free(ui->video_entries);
    ui->video_entries = NULL;
    ui->video_entry_count = 0;
    ui->video_player_input_pending = 0;
    ui->video_player_skip_input = 0;
    ui->vid_viewing = 0;
}

static void qs_flush_cfw(Ui *ui);

void ui_free(Ui *ui)
{
    qs_flush_cfw(ui);
    ui_video_player_close(ui);
    if (ui->list) {
        stop_arrange(ui); /* en påbörjad flytt sparas */
        last_save(ui);
    }
    tex_free(ui->bg_old);
    tex_free(ui->bg_cur);
    ui->bg_old = ui->bg_cur = NULL;
    tex_free(ui->logo_cur);
    ui->logo_cur = NULL;
    tex_free(ui->cat_bg);
    ui->cat_bg = NULL;
    ui->cat_bg_for = -1;
    tex_free(ui->cover);
    ui->cover = NULL;
    loader_cover_clear();
    pic_clear_tex(ui);
    ui->pic_viewing = 0;
    ui->pic_folder = -1;
    ui->pic_folder_path[0] = 0;
    tex_free(ui->vid_thumb);
    ui->vid_thumb = NULL;
    ui->vid_thumb_for = -1;
    media_free();
    tex_free(s_wall);
    s_wall = NULL;
    strcpy(s_wall_for, "\1");
    for (int i = 0; i < UI_ICON_COUNT; i++) {
        tex_free(s_mask_tex[i]);
        s_mask_tex[i] = NULL;
    }
    tex_free(s_search_tex);
    s_search_tex = NULL;
    for (int i = 0; i < 4; i++) {
        tex_free(s_tab_tex[i]);
        s_tab_tex[i] = NULL;
    }
    tex_free(s_shld_plate_tex);
    tex_free(s_shld_l_tex);
    tex_free(s_shld_r_tex);
    tex_free(s_ps_logo_tex);
    s_shld_plate_tex = s_shld_l_tex = s_shld_r_tex = s_ps_logo_tex = NULL;
    for (int t = 0; t < TAB_COUNT; t++) {
        free(ui->views[t].idx);
        ui->views[t].idx = NULL;
        ui->views[t].count = 0;
    }
    ui->list = NULL; /* last.txt sparas bara en gång */
    free(s_meta);
    s_meta = NULL;
    s_meta_n = 0;
}

void ui_replay_intro(Ui *ui)
{
    ui->intro = g_reduce_motion ? 1.0f : 0.0f;
    if (ui->tab < TAB_MUSIC)
        ui->pos = ui->sel[ui->tab] + row_entry_offset(ui->tab, 1);
}

void ui_toast(Ui *ui, const char *msg)
{
    snprintf(ui->toast, sizeof(ui->toast), "%s", msg);
    ui->toast_time = 2.8f;
}

/* --- uppdatering --- */

/* Riktning med knapprepetition: ±1 = vänster/höger, ±2 = upp/ner (bara i rutnätet) */
static int step_input(Ui *ui, const UiInput *in, float dt, int vertical)
{
    int dir = 0;
    if ((in->held & PSP_CTRL_LEFT) || in->lx < 40) dir = -1;
    if ((in->held & PSP_CTRL_RIGHT) || in->lx > 215) dir = 1;
    if (vertical && ((in->held & PSP_CTRL_UP) || in->ly < 40)) dir = -2;
    if (vertical && ((in->held & PSP_CTRL_DOWN) || in->ly > 215)) dir = 2;
    if (!dir) {
        ui->repeat_dir = 0;
        return 0;
    }
    if (dir != ui->repeat_dir) { /* ny riktning: flytta direkt */
        ui->repeat_dir = dir;
        ui->repeat_timer = 0.32f;
        ui->repeat_held = 0;
        return dir;
    }
    ui->repeat_held += dt;
    ui->repeat_timer -= dt;
    if (ui->repeat_timer <= 0) {
        ui->repeat_timer += ui->repeat_held > 1.2f ? 0.045f : 0.085f;
        return dir;
    }
    return 0;
}

/* Nästa plats bland n poster: ett nytt tryck i kanten går runt till andra änden, en hållen
 * knapp stannar i kanten – så att man inte råkar rulla förbi sista spelet (issue #32) */
static int step_wrap(const Ui *ui, int cur, int delta, int n)
{
    int next = cur + delta;
    if (next >= 0 && next < n)
        return next;
    if (ui->repeat_held > 0 || n <= 0)
        return cur;
    return (next % n + n) % n;
}

static void update_background(Ui *ui, float dt)
{
    int sel = g_theme_art ? ui_selected(ui) : -1; /* bilderna avstängda: bara temats yta */
    int idx;
    Texture *tex, *logo;
    if (loader_take_bg(&idx, &tex, &logo)) {
        if (idx == sel && idx != ui->bg_index) {
            tex_free(ui->bg_old);
            tex_free(ui->logo_cur); /* loggan tonas bara in – den gamla hör till ett annat kort */
            ui->bg_old = ui->bg_cur;
            ui->bg_cur = tex;
            ui->logo_cur = logo;
            ui->bg_index = idx;
            ui->bg_fade = 0;
        } else {
            tex_free(tex); /* hann flytta vidare */
            tex_free(logo);
        }
    }
    if (ui->still >= BG_DELAY && sel >= 0 && ui->bg_index != sel)
        loader_request_bg(sel);
    if (sel < 0 && ui->bg_cur) { /* tom flik: tona ut bilden */
        tex_free(ui->bg_old);
        ui->bg_old = ui->bg_cur;
        ui->bg_cur = NULL;
        ui->bg_index = -1;
        ui->bg_fade = 0;
    }
    if (sel < 0 && ui->logo_cur) {
        tex_free(ui->logo_cur);
        ui->logo_cur = NULL;
    }
    ui->bg_fade = clampf(ui->bg_fade + dt * BG_FADE * (g_reduce_motion ? 3.5f : 1.0f), 0, 1);
    if (ui->bg_fade >= 1 && ui->bg_old) {
        tex_free(ui->bg_old);
        ui->bg_old = NULL;
    }
}

/* Omslaget till låten som spelas: begärs när låten byts och tonas in när det är laddat */
static void update_cover(Ui *ui, float dt)
{
    int cur = music_current();
    if (cur != ui->cover_for) {
        tex_free(ui->cover);
        ui->cover = NULL;
        ui->cover_for = cur;
        ui->cover_fade = 0;
        if (cur >= 0)
            loader_request_cover(cur);
    }
    int idx;
    Texture *tex;
    if (loader_take_cover(&idx, &tex)) {
        if (idx == ui->cover_for && !ui->cover)
            ui->cover = tex;
        else
            tex_free(tex); /* låten hann bytas */
    }
    if (ui->cover)
        ui->cover_fade = clampf(ui->cover_fade + dt * (g_reduce_motion ? 14.0f : 4.0f), 0, 1);
}

/* Music grouping: Albums (merges multi-artist compilations), Folders (XMB-style relative paths under MUSIC/),
 * Artists (artist -> albums by release year -> songs by track number), and Album Artists (same, falling back to artist).
 * s_grp_tracks holds canonical track indices grouped into contiguous slices [s_grp_first[k-1], s_grp_first[k]). */
enum {
    MUSIC_GRP_ALBUMS = 0,
    MUSIC_GRP_FOLDERS = 1,
    MUSIC_GRP_ARTISTS = 2,
    MUSIC_GRP_ALBUM_ARTISTS = 3,
    MUSIC_GRP_COUNT = 4
};
#define MAX_ALBUMS 300
#define MAX_ARTIST_ALBUMS 250
#define MAX_MUSIC_TRACKS 1000

typedef struct {
    char key[96];
    char title[64];
    char sub[64];
    char artist[64];
    int head;
    int tail;
    int count;
    int rep_track;
    int multi_artist;
} MusicGroup;

typedef struct {
    const char *key; /* "" for Unknown Album, otherwise points to Track.album for the active music generation */
    char title[64];
    char sub[48];
    u16 year;
    int head;
    int tail;
    int count;
    int first;
    int rep_track;
} ArtistAlbum;

static MusicGroup s_groups[MAX_ALBUMS];
static int s_grp_tracks[MAX_MUSIC_TRACKS], s_grp_next[MAX_MUSIC_TRACKS], s_track_grp[MAX_MUSIC_TRACKS];
static int s_grp_first[MAX_ALBUMS + 1], s_ngrp, s_grp_gen = -1, s_grp_count = -1, s_grp_mode = -1;
static const char *s_grp_lang_music, *s_grp_lang_artist, *s_grp_lang_various, *s_grp_lang_tracks;

/* Cached per-artist album list for Artists / Album Artists drill-down (built once on selection). */
static ArtistAlbum s_art_albums[MAX_ARTIST_ALBUMS];
static int s_art_tracks[MAX_MUSIC_TRACKS];
static u8 s_art_track_alb[MAX_MUSIC_TRACKS];
static int s_nart_alb, s_art_track_count, s_art_gen = -1, s_art_mode = -1, s_art_idx = -1;
static const char *s_art_lang_unk_alb, *s_art_lang_tracks;

static int music_is_artist_mode(int mode)
{
    return mode == MUSIC_GRP_ARTISTS || mode == MUSIC_GRP_ALBUM_ARTISTS;
}

static StrId music_group_label(int mode)
{
    switch (mode) {
    case MUSIC_GRP_FOLDERS:       return S_FOLDERS;
    case MUSIC_GRP_ARTISTS:       return S_ARTISTS;
    case MUSIC_GRP_ALBUM_ARTISTS: return S_ALBUM_ARTISTS;
    default:                      return S_ALBUMS;
    }
}

static const char *find_music_root(const char *path)
{
    for (const char *p = path; *p; p++) {
        if (!strncasecmp(p, "/music/", 7))
            return p + 7;
    }
    return NULL;
}

static void track_rel_folder(const char *path, char *out, int out_size)
{
    out[0] = 0;
    const char *root = find_music_root(path);
    if (root) {
        const char *last = strrchr(root, '/');
        if (!last || last == root)
            return;
        int len = (int)(last - root);
        if (len >= out_size)
            len = out_size - 1;
        memcpy(out, root, len);
        out[len] = 0;
        return;
    }
    const char *last = strrchr(path, '/');
    if (last && last > path) {
        const char *prev = last - 1;
        while (prev > path && *prev != '/')
            prev--;
        if (*prev == '/')
            prev++;
        int len = (int)(last - prev);
        if (len >= out_size)
            len = out_size - 1;
        memcpy(out, prev, len);
        out[len] = 0;
    }
}

static int cmp_music_text(const char *a, const char *b)
{
    if (!a[0] || !b[0])
        return !a[0] - !b[0];
    return strcasecmp(a, b);
}

static int cmp_music_group(const void *a, const void *b)
{
    const MusicGroup *x = a, *y = b;
    /* Keep root/empty key last so named albums/folders appear first */
    if (!x->key[0] || !y->key[0])
        return !x->key[0] - !y->key[0];
    int c = cmp_music_text(x->title, y->title);
    return c ? c : cmp_music_text(x->key, y->key);
}

static int cmp_folder_track(const void *a, const void *b)
{
    int ia = *(const int *)a, ib = *(const int *)b;
    const Track *ta = music_track(ia), *tb = music_track(ib);
    if (!ta || !tb)
        return ia - ib;
    int c = strcasecmp(ta->path, tb->path);
    return c ? c : (ia - ib);
}

static int cmp_artist_album(const void *a, const void *b)
{
    const ArtistAlbum *x = a, *y = b;
    /* Keep Unknown Album last */
    if (!x->key[0] || !y->key[0])
        return !x->key[0] - !y->key[0];
    /* Oldest release year first, albums with no year last */
    if ((x->year == 0) != (y->year == 0))
        return x->year == 0 ? 1 : -1;
    if (x->year != y->year)
        return (int)x->year - (int)y->year;
    return cmp_music_text(x->title, y->title);
}

static int cmp_album_track(const void *a, const void *b)
{
    int ia = *(const int *)a, ib = *(const int *)b;
    const Track *ta = music_track(ia), *tb = music_track(ib);
    if (!ta || !tb)
        return ia - ib;
    /* Track number ascending, missing track number last, then by title */
    if ((ta->trackno == 0) != (tb->trackno == 0))
        return ta->trackno == 0 ? 1 : -1;
    if (ta->trackno != tb->trackno)
        return (int)ta->trackno - (int)tb->trackno;
    int c = cmp_music_text(ta->title, tb->title);
    return c ? c : strcasecmp(ta->path, tb->path);
}

static void ensure_music_groups(int mode)
{
    int n = music_count();
    if (n > MAX_MUSIC_TRACKS)
        n = MAX_MUSIC_TRACKS;
    if (s_grp_gen == music_generation() && s_grp_count == n && s_grp_mode == mode
        && s_grp_lang_music == L(S_TAB_MUSIC) && s_grp_lang_artist == L(S_UNKNOWN_ARTIST)
        && s_grp_lang_various == L(S_VARIOUS_ARTISTS) && s_grp_lang_tracks == L(S_TRACKS))
        return;

    s_grp_gen = music_generation();
    s_grp_count = n;
    s_grp_mode = mode;
    s_grp_lang_music = L(S_TAB_MUSIC);
    s_grp_lang_artist = L(S_UNKNOWN_ARTIST);
    s_grp_lang_various = L(S_VARIOUS_ARTISTS);
    s_grp_lang_tracks = L(S_TRACKS);
    s_ngrp = 0;
    s_art_idx = -1;
    s_nart_alb = 0;
    s_art_track_count = 0;
    for (int i = 0; i < n; i++) {
        s_grp_next[i] = -1;
        s_track_grp[i] = 0;
    }

    for (int i = 0; i < n; i++) {
        const Track *t = music_track(i);
        if (!t)
            continue;
        char key[96];
        if (mode == MUSIC_GRP_FOLDERS)
            track_rel_folder(t->path, key, sizeof(key));
        else if (mode == MUSIC_GRP_ARTISTS)
            snprintf(key, sizeof(key), "%s", t->artist);
        else if (mode == MUSIC_GRP_ALBUM_ARTISTS)
            snprintf(key, sizeof(key), "%s", t->album_artist[0] ? t->album_artist : t->artist);
        else
            snprintf(key, sizeof(key), "%s", t->album);

        int g = -1;
        for (int k = 0; k < s_ngrp; k++) {
            if (!strcasecmp(s_groups[k].key, key)) {
                g = k;
                break;
            }
        }
        if (g < 0) {
            if (s_ngrp >= MAX_ALBUMS)
                continue;
            g = s_ngrp++;
            MusicGroup *mg = &s_groups[g];
            memset(mg, 0, sizeof(*mg));
            snprintf(mg->key, sizeof(mg->key), "%s", key);
            if (mode == MUSIC_GRP_FOLDERS) {
                if (!key[0]) {
                    snprintf(mg->title, sizeof(mg->title), "%s", L(S_TAB_MUSIC));
                } else {
                    const char *leaf = strrchr(key, '/');
                    snprintf(mg->title, sizeof(mg->title), "%s", leaf ? leaf + 1 : key);
                }
            } else if (music_is_artist_mode(mode)) {
                snprintf(mg->title, sizeof(mg->title), "%s", key[0] ? key : L(S_UNKNOWN_ARTIST));
            } else {
                snprintf(mg->title, sizeof(mg->title), "%s", key[0] ? key : L(S_TAB_MUSIC));
            }
            mg->head = mg->tail = i;
            mg->count = 1;
            if (t->artist[0])
                snprintf(mg->artist, sizeof(mg->artist), "%s", t->artist);
        } else {
            MusicGroup *mg = &s_groups[g];
            s_grp_next[mg->tail] = i;
            mg->tail = i;
            mg->count++;
            if (t->artist[0]) {
                if (!mg->artist[0])
                    snprintf(mg->artist, sizeof(mg->artist), "%s", t->artist);
                else if (strcasecmp(mg->artist, t->artist))
                    mg->multi_artist = 1;
            }
        }
    }

    if (s_ngrp > 1)
        qsort(s_groups, s_ngrp, sizeof(MusicGroup), cmp_music_group);

    int pos = 0;
    for (int g = 0; g < s_ngrp; g++) {
        MusicGroup *mg = &s_groups[g];
        s_grp_first[g] = pos;
        for (int idx = mg->head; idx >= 0 && pos < n; idx = s_grp_next[idx])
            s_grp_tracks[pos++] = idx;
        int end = pos;
        if (mode == MUSIC_GRP_FOLDERS && end - s_grp_first[g] > 1)
            qsort(&s_grp_tracks[s_grp_first[g]], end - s_grp_first[g], sizeof(int), cmp_folder_track);
        mg->rep_track = s_grp_tracks[s_grp_first[g]];
        for (int p = s_grp_first[g]; p < end; p++)
            s_track_grp[s_grp_tracks[p]] = g + 1;

        if (mode == MUSIC_GRP_FOLDERS) {
            const char *leaf = strrchr(mg->key, '/');
            if (leaf && leaf > mg->key) {
                int plen = (int)(leaf - mg->key);
                snprintf(mg->sub, sizeof(mg->sub), "%.*s · %d", plen, mg->key, mg->count);
            } else {
                snprintf(mg->sub, sizeof(mg->sub), "%d %s", mg->count, L(S_TRACKS));
            }
        } else if (music_is_artist_mode(mode)) {
            snprintf(mg->sub, sizeof(mg->sub), "%d %s", mg->count, L(S_TRACKS));
        } else {
            const char *art = mg->multi_artist ? L(S_VARIOUS_ARTISTS)
                            : (mg->artist[0] ? mg->artist : L(S_UNKNOWN_ARTIST));
            snprintf(mg->sub, sizeof(mg->sub), "%s · %d", art, mg->count);
        }
    }
    s_grp_first[s_ngrp] = pos;
}

static void ensure_artist_albums(int mode, int artist_idx)
{
    ensure_music_groups(mode);
    if (!music_is_artist_mode(mode) || artist_idx < 1 || artist_idx > s_ngrp) {
        s_nart_alb = 0;
        s_art_track_count = 0;
        s_art_idx = -1;
        return;
    }
    if (s_art_gen == s_grp_gen && s_art_mode == mode && s_art_idx == artist_idx
        && s_art_lang_unk_alb == L(S_UNKNOWN_ALBUM) && s_art_lang_tracks == L(S_TRACKS))
        return;

    s_art_gen = s_grp_gen;
    s_art_mode = mode;
    s_art_idx = artist_idx;
    s_art_lang_unk_alb = L(S_UNKNOWN_ALBUM);
    s_art_lang_tracks = L(S_TRACKS);
    s_nart_alb = 0;
    s_art_track_count = 0;
    memset(s_art_track_alb, 0, sizeof(s_art_track_alb));

    int lo = s_grp_first[artist_idx - 1];
    int hi = s_grp_first[artist_idx];
    for (int p = lo; p < hi; p++) {
        int tidx = s_grp_tracks[p];
        const Track *t = music_track(tidx);
        if (!t || tidx < 0 || tidx >= MAX_MUSIC_TRACKS)
            continue;
        s_grp_next[tidx] = -1; /* reuse scratch next links (free after ensure_music_groups) */
        const char *akey = t->has_album_tag ? t->album : "";
        int a = -1;
        for (int k = 0; k < s_nart_alb; k++) {
            if (!strcasecmp(s_art_albums[k].key, akey)) {
                a = k;
                break;
            }
        }
        if (a < 0) {
            if (s_nart_alb >= MAX_ARTIST_ALBUMS)
                continue;
            a = s_nart_alb++;
            ArtistAlbum *alb = &s_art_albums[a];
            memset(alb, 0, sizeof(*alb));
            alb->key = akey;
            snprintf(alb->title, sizeof(alb->title), "%s", akey[0] ? akey : L(S_UNKNOWN_ALBUM));
            alb->year = t->year;
            alb->head = alb->tail = tidx;
            alb->count = 1;
        } else {
            ArtistAlbum *alb = &s_art_albums[a];
            s_grp_next[alb->tail] = tidx;
            alb->tail = tidx;
            alb->count++;
            if (t->year && (!alb->year || t->year < alb->year))
                alb->year = t->year;
        }
    }

    if (s_nart_alb > 1)
        qsort(s_art_albums, s_nart_alb, sizeof(ArtistAlbum), cmp_artist_album);

    int pos = 0;
    for (int a = 0; a < s_nart_alb; a++) {
        ArtistAlbum *alb = &s_art_albums[a];
        alb->first = pos;
        for (int idx = alb->head; idx >= 0 && pos < MAX_MUSIC_TRACKS; idx = s_grp_next[idx])
            s_art_tracks[pos++] = idx;
        int cnt = pos - alb->first;
        alb->count = cnt;
        if (cnt > 1)
            qsort(&s_art_tracks[alb->first], cnt, sizeof(int), cmp_album_track);
        alb->rep_track = cnt > 0 ? s_art_tracks[alb->first] : 0;
        for (int p = alb->first; p < pos; p++)
            s_art_track_alb[s_art_tracks[p]] = (u8)(a + 1);
        if (alb->year > 0)
            snprintf(alb->sub, sizeof(alb->sub), "%u · %d", (unsigned)alb->year, alb->count);
        else
            snprintf(alb->sub, sizeof(alb->sub), "%d %s", alb->count, L(S_TRACKS));
    }
    s_art_track_count = pos;
}

static int music_view_count(const Ui *ui)
{
    ensure_music_groups(ui->music_group);
    if (music_is_artist_mode(ui->music_group)) {
        if (ui->music_artist >= 1 && ui->music_artist <= s_ngrp) {
            ensure_artist_albums(ui->music_group, ui->music_artist);
            int k = ui->music_album;
            if (k >= 1 && k <= s_nart_alb)
                return s_art_albums[k - 1].count;
            return s_art_track_count;
        }
        return music_count();
    }
    int k = ui->music_album;
    if (k >= 1 && k <= s_ngrp)
        return s_grp_first[k] - s_grp_first[k - 1];
    return music_count();
}

static int music_view_track(const Ui *ui, int pos)
{
    if (music_is_artist_mode(ui->music_group)) {
        if (ui->music_artist >= 1 && ui->music_artist <= s_ngrp) {
            ensure_artist_albums(ui->music_group, ui->music_artist);
            int k = ui->music_album;
            if (k >= 1 && k <= s_nart_alb) {
                const ArtistAlbum *alb = &s_art_albums[k - 1];
                if (pos >= 0 && pos < alb->count)
                    return s_art_tracks[alb->first + pos];
                return -1;
            }
            if (pos >= 0 && pos < s_art_track_count)
                return s_art_tracks[pos];
            return -1;
        }
        return pos >= 0 && pos < music_count() ? pos : -1;
    }
    int k = ui->music_album;
    if (k >= 1 && k <= s_ngrp) {
        int lo = s_grp_first[k - 1];
        int cnt = s_grp_first[k] - lo;
        if (pos >= 0 && pos < cnt)
            return s_grp_tracks[lo + pos];
        return -1;
    }
    return pos >= 0 && pos < music_count() ? pos : -1;
}

static void music_sync_scroll(int sel, int total, int *target)
{
    int row = sel / MGRID_COLS;
    int max_row = total > 0 ? (total - 1) / MGRID_COLS : 0;
    if (row < *target)
        *target = row;
    if (row > *target + MGRID_VIS_ROWS - 1)
        *target = row - (MGRID_VIS_ROWS - 1);
    int max_top = max_row - (MGRID_VIS_ROWS - 1);
    if (max_top < 0)
        max_top = 0;
    if (*target > max_top)
        *target = max_top;
    if (*target < 0)
        *target = 0;
}

static void music_sync_grid_scroll(Ui *ui)
{
    if (music_is_artist_mode(ui->music_group)) {
        music_sync_scroll(ui->artist_sel, s_ngrp, &ui->artist_target);
        if (ui->music_artist >= 1)
            music_sync_scroll(ui->album_sel, s_nart_alb, &ui->album_target);
    } else {
        music_sync_scroll(ui->album_sel, s_ngrp + 1, &ui->album_target);
    }
}

/* Musikfliken: Rutnät med album/mappar/artister (standard) + låtlista med omslag.
 * SELECT växlar mellan Albums, Folders, Artists och Album Artists, △ växlar vy, □ blandar, × öppnar/spelar. */
static void update_music(Ui *ui, const UiInput *in, float dt)
{
    int n = music_count();
    ensure_music_groups(ui->music_group);
    if (music_is_artist_mode(ui->music_group)) {
        if (ui->music_artist > s_ngrp)
            ui->music_artist = 0;
        if (ui->artist_sel < 0 || ui->artist_sel >= s_ngrp)
            ui->artist_sel = 0;
        if (ui->music_artist >= 1) {
            ensure_artist_albums(ui->music_group, ui->music_artist);
            if (ui->music_album > s_nart_alb)
                ui->music_album = 0;
            if (ui->album_sel < 0 || ui->album_sel >= s_nart_alb)
                ui->album_sel = 0;
        } else {
            ui->music_album = 0;
            ui->album_sel = 0;
        }
    } else {
        ui->music_artist = 0;
        if (ui->music_album > s_ngrp)
            ui->music_album = 0;
        if (ui->album_sel > s_ngrp)
            ui->album_sel = 0;
    }
    int vcount = music_view_count(ui);
    if (ui->music_sel < 0 || ui->music_sel >= vcount)
        ui->music_sel = 0;

    if (ui->music_step_time > 0.0f)
        ui->music_step_time -= dt;
    if (ui->music_panel_guard && !(in->held & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)))
        ui->music_panel_guard = 0;
    if (!n)
        ui->music_panel_focus = 0;

    int playing = music_current() >= 0 && music_state() != MUSIC_STOPPED;

    if (ui->music_panel_focus) {
        if (ui->intro >= 1 && !ui->music_panel_guard && !playing && (in->pressed & PSP_CTRL_LEFT)) {
            ui->music_panel_focus = 0;
            ui->repeat_dir = -1;
            ui->repeat_held = 0.01f;
            sound_play(SND_MOVE);
            return;
        }
    } else if (ui->music_view) {
        int artist_lvl0 = music_is_artist_mode(ui->music_group) && ui->music_artist == 0;
        int total = artist_lvl0 ? s_ngrp : (music_is_artist_mode(ui->music_group) ? s_nart_alb : s_ngrp + 1);
        int *gsel = artist_lvl0 ? &ui->artist_sel : &ui->album_sel;
        int move = step_input(ui, in, dt, 1);
        if (move && total > 0) {
            int col = *gsel % MGRID_COLS;
            if (move == 1 && n > 0 && (col == MGRID_COLS - 1 || *gsel == total - 1)) {
                if (ui->repeat_held == 0.0f) {
                    ui->music_panel_focus = 1;
                    ui->music_panel_guard = 1;
                    ui->seek_dir = ui->seeking = 0;
                    sound_play(SND_MOVE);
                }
            } else {
                int next = *gsel;
                if (move == -1 || move == 1) {
                    next = step_wrap(ui, *gsel, move, total);
                } else {
                    int cand = *gsel + (move < 0 ? -MGRID_COLS : MGRID_COLS);
                    if (cand >= 0 && cand < total) {
                        next = cand;
                    } else if (move > 0 && *gsel / MGRID_COLS < (total - 1) / MGRID_COLS) {
                        next = total - 1;
                    }
                }
                if (next != *gsel) {
                    *gsel = next;
                    sound_play(SND_MOVE);
                }
            }
        }
    } else {
        if (!playing && (in->pressed & PSP_CTRL_RIGHT) && n > 0) {
            ui->music_panel_focus = 1;
            ui->music_panel_guard = 1;
            ui->seek_dir = ui->seeking = 0;
            sound_play(SND_MOVE);
        } else {
            UiInput vert = *in; /* ← → ska inte upprepas när de hålls in i låtlistan */
            vert.held &= ~(PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
            vert.lx = 128;
            int move = step_input(ui, &vert, dt, 1) / 2;
            if (move && vcount > 0) {
                int next = step_wrap(ui, ui->music_sel, move, vcount);
                if (next != ui->music_sel) {
                    ui->music_sel = next;
                    sound_play(SND_MOVE);
                }
            }
        }
    }

    if (ui->intro < 1)
        return;

    u32 back_btn = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
    if (in->pressed & back_btn) {
        if (ui->music_panel_focus) {
            ui->music_panel_focus = 0;
            ui->seek_dir = ui->seeking = 0;
        } else if (!ui->music_view) { /* låtlistan → album/mapp/artistrutnät */
            ui->music_view = 1;
            if (music_is_artist_mode(ui->music_group)) {
                if (ui->music_artist >= 1 && ui->music_album >= 1 && ui->music_album <= s_nart_alb)
                    ui->album_sel = ui->music_album - 1;
            } else {
                ui->album_sel = ui->music_album;
            }
            ui->seek_dir = ui->seeking = 0;
            music_sync_grid_scroll(ui);
        } else if (music_is_artist_mode(ui->music_group) && ui->music_artist >= 1) { /* artistens album → artister */
            ui->artist_sel = ui->music_artist - 1;
            ui->music_artist = 0;
            ui->music_album = 0;
            ui->seek_dir = ui->seeking = 0;
            music_sync_grid_scroll(ui);
        } else {
            switch_tab(ui, g_tab_media ? TAB_MEDIA : TAB_GAMES);
        }
        sound_play(SND_BACK);
        return;
    }
    if (!n)
        return;

    if (!ui->music_panel_focus && (in->pressed & PSP_CTRL_SELECT)) {
        ui->music_group = (ui->music_group + 1) % MUSIC_GRP_COUNT;
        ensure_music_groups(ui->music_group);
        ui->music_artist = 0;
        ui->artist_sel = ui->artist_target = 0;
        ui->artist_scroll = 0.0f;
        ui->music_album = 0;
        ui->album_sel = ui->album_target = 0;
        ui->album_scroll = 0.0f;
        ui->music_sel = ui->music_target = 0;
        ui->music_scroll = 0.0f;
        ui->music_view = 1;
        ui->seek_dir = ui->seeking = 0;
        sound_play(SND_TOGGLE);
    }

    if (in->pressed & PSP_CTRL_TRIANGLE) {
        if (ui->music_panel_focus) {
            ui->music_panel_focus = 0;
            ui->music_view = 0;
            vcount = music_view_count(ui);
            if (ui->music_sel >= vcount)
                ui->music_sel = 0;
            ui->seek_dir = ui->seeking = 0;
            sound_play(SND_CLOSE);
        } else {
            ui->music_view ^= 1;
            if (ui->music_view) {
                if (music_is_artist_mode(ui->music_group)) {
                    if (ui->music_artist >= 1 && ui->music_album >= 1 && ui->music_album <= s_nart_alb)
                        ui->album_sel = ui->music_album - 1;
                } else {
                    ui->album_sel = ui->music_album;
                }
                ui->seek_dir = ui->seeking = 0;
                music_sync_grid_scroll(ui);
            } else {
                if (music_is_artist_mode(ui->music_group))
                    ui->music_album = 0;
                vcount = music_view_count(ui);
                if (ui->music_sel >= vcount)
                    ui->music_sel = 0;
                ui->music_target = 0;
                ui->music_scroll = 0.0f;
            }
            sound_play(ui->music_view ? SND_OPEN : SND_CLOSE);
        }
    }

    /* ← → i spelkortet eller låtlistan: kort tryck byter låt, håll för att spola */
    int allow_transport = ui->music_panel_focus ? !ui->music_panel_guard : !ui->music_view;
    int dir = allow_transport ? ((in->held & PSP_CTRL_RIGHT) ? 1 : (in->held & PSP_CTRL_LEFT) ? -1 : 0) : 0;
    if (ui->seek_show > 0)
        ui->seek_show -= dt;
    if (dir && playing) {
        if (dir != ui->seek_dir) {
            ui->seek_dir = dir;
            ui->seek_held = 0;
            ui->seeking = 0;
        }
        ui->seek_held += dt;
        float dur = music_duration();
        if (!ui->seeking && ui->seek_held >= SEEK_HOLD && dur > 0) {
            ui->seeking = 1;
            ui->seek_pos = music_elapsed();
        }
        if (ui->seeking) {
            float speed = ui->seek_held < 1.5f ? 8 : ui->seek_held < 3.0f ? 20 : 45;
            ui->seek_pos = clampf(ui->seek_pos + dir * speed * dt, 0, dur > 1 ? dur - 1 : 0);
        }
    } else if (ui->seek_dir) {
        if (ui->seeking && playing) {
            music_seek(ui->seek_pos);
            ui->seek_show = 0.5f;
        } else if (playing) {
            if (ui->seek_dir > 0)
                music_next();
            else
                music_prev();
            ui->music_step_dir = ui->seek_dir;
            ui->music_step_time = 0.22f;
            sound_play(SND_MUSIC_ACT);
        }
        ui->seek_dir = 0;
        ui->seeking = 0;
    }

    if (in->pressed & PSP_CTRL_SQUARE) {
        g_shuffle ^= 1;
        config_save(g_data_dir);
        ui_toast(ui, L(g_shuffle ? S_SHUFFLE_ON : S_SHUFFLE_OFF));
        sound_play(g_shuffle ? SND_TOGGLE : SND_TOGGLE_OFF);
    }

    u32 confirm = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    if (in->pressed & confirm) {
        if (ui->music_panel_focus) {
            if (playing) {
                music_toggle_pause();
                sound_play(SND_MUSIC_ACT);
            } else {
                int tidx = music_view_track(ui, ui->music_sel);
                if (tidx < 0 && n > 0)
                    tidx = 0;
                if (tidx >= 0) {
                    music_play(tidx);
                    sound_play(SND_MUSIC_ACT);
                }
            }
        } else if (ui->music_view) {
            if (music_is_artist_mode(ui->music_group)) {
                if (ui->music_artist == 0) {
                    if (s_ngrp > 0) {
                        ui->music_artist = ui->artist_sel + 1;
                        ensure_artist_albums(ui->music_group, ui->music_artist);
                        ui->music_album = 0;
                        ui->album_sel = ui->album_target = 0;
                        ui->album_scroll = 0.0f;
                        sound_play(SND_SELECT);
                    }
                } else if (s_nart_alb > 0) {
                    ui->music_album = ui->album_sel + 1;
                    ui->music_view = 0;
                    ui->music_sel = ui->music_target = 0;
                    ui->music_scroll = 0;
                    sound_play(SND_SELECT);
                }
            } else { /* öppnar valt album/mapp (0 = alla låtar) */
                ui->music_album = ui->album_sel;
                ui->music_view = 0;
                ui->music_sel = ui->music_target = 0;
                ui->music_scroll = 0;
                sound_play(SND_SELECT);
            }
        } else {
            int tidx = music_view_track(ui, ui->music_sel);
            if (tidx >= 0) {
                if (playing && tidx == music_current())
                    music_toggle_pause();
                else
                    music_play(tidx);
                sound_play(SND_MUSIC_ACT);
            }
        }
    }

    vcount = music_view_count(ui);
    if (ui->music_sel < ui->music_target)
        ui->music_target = ui->music_sel;
    if (ui->music_sel > ui->music_target + MTRACK_ROWS - 1)
        ui->music_target = ui->music_sel - (MTRACK_ROWS - 1);
    if (ui->music_target > vcount - MTRACK_ROWS)
        ui->music_target = vcount > MTRACK_ROWS ? vcount - MTRACK_ROWS : 0;
    ui->music_scroll = approach(ui->music_scroll, ui->music_target, 14.0f, dt);

    music_sync_grid_scroll(ui);
    if (music_is_artist_mode(ui->music_group)) {
        ui->artist_scroll = approach(ui->artist_scroll, ui->artist_target, 14.0f, dt);
        if (ui->music_artist >= 1)
            ui->album_scroll = approach(ui->album_scroll, ui->album_target, 14.0f, dt);
    } else {
        ui->album_scroll = approach(ui->album_scroll, ui->album_target, 14.0f, dt);
    }
}

/* --- bildfliken (TAB_PICTURES) --- */

#define MAX_PICS        500
#define MAX_PIC_FOLDERS 256
enum { PIC_DEV_MS0 = 0, PIC_DEV_EF0 = 1 };

typedef struct {
    char path[256];
    char dir_path[192]; /* exact directory path key so ms0:/PICTURE/X and ef0:/PICTURE/X never merge */
    char title[64];
    char sub[64];
    int folder_idx;
} PicItem;

typedef struct {
    char dir_path[192];
    char name[64];
    int first;          /* contiguous slice start in s_pics[] */
    int count;          /* stored PicItem count in s_pics[first .. first + count) */
    int total_count;    /* true enumerated count of supported images in this folder */
    int scan_id;
    u8 storage;         /* PIC_DEV_MS0 / PIC_DEV_EF0 */
    u8 dup_name;        /* 1 if another folder shares display name on the other storage */
} PicFolder;

/* Listorna som visas (bara huvudtråden rör dem) och listorna som bakgrundstråden fyller */
static PicItem *s_pics, *s_scan_pics;
static int s_npics, s_pics_cap, s_scan_npics, s_scan_pics_cap;
static PicFolder *s_pic_folders, *s_scan_folders;
static int s_npic_folders, s_pic_folders_cap, s_scan_nfolders, s_scan_folders_cap;
static volatile int s_media_quit; /* ui_free: bakgrundsskanningen ska sluta */

static const char *pic_base_name(const char *path)
{
    const char *s = strrchr(path, '/');
    return (s && s[1]) ? s + 1 : path;
}

static int cmp_pic_folder(const void *a, const void *b)
{
    const PicFolder *x = a, *y = b;
    int c = strcasecmp(x->name, y->name);
    if (c)
        return c;
    if (x->storage != y->storage)
        return (int)x->storage - (int)y->storage;
    return strcasecmp(x->dir_path, y->dir_path);
}

static int cmp_pic(const void *a, const void *b)
{
    const PicItem *x = a, *y = b;
    if (x->folder_idx != y->folder_idx)
        return x->folder_idx - y->folder_idx;
    int c = strcasecmp(pic_base_name(x->path), pic_base_name(y->path));
    return c ? c : strcasecmp(x->path, y->path);
}

static int add_scan_folder(const char *dir_path, const char *name, u8 storage)
{
    if (s_scan_nfolders >= MAX_PIC_FOLDERS)
        return -1;
    if (s_scan_nfolders >= s_scan_folders_cap) {
        int ncap = s_scan_folders_cap ? s_scan_folders_cap * 2 : 16;
        if (ncap > MAX_PIC_FOLDERS)
            ncap = MAX_PIC_FOLDERS;
        PicFolder *f = realloc(s_scan_folders, (size_t)ncap * sizeof(*s_scan_folders));
        if (!f)
            return -1;
        s_scan_folders = f;
        s_scan_folders_cap = ncap;
    }
    int idx = s_scan_nfolders++;
    PicFolder *fl = &s_scan_folders[idx];
    memset(fl, 0, sizeof(*fl));
    snprintf(fl->dir_path, sizeof(fl->dir_path), "%s", dir_path);
    snprintf(fl->name, sizeof(fl->name), "%s", name && name[0] ? name : "PICTURE");
    fl->scan_id = idx;
    fl->storage = storage;
    return idx;
}

static void add_pic(const char *path, const char *dir_path, const char *name, const char *dot, int fidx)
{
    if (fidx < 0 || fidx >= s_scan_nfolders)
        return;
    s_scan_folders[fidx].total_count++;
    if (s_scan_npics >= MAX_PICS)
        return;
    if (s_scan_npics >= s_scan_pics_cap) {
        int ncap = s_scan_pics_cap ? s_scan_pics_cap * 2 : 32;
        if (ncap > MAX_PICS)
            ncap = MAX_PICS;
        PicItem *p = realloc(s_scan_pics, (size_t)ncap * sizeof(*s_scan_pics));
        if (!p)
            return;
        s_scan_pics = p;
        s_scan_pics_cap = ncap;
    }
    PicItem *it = &s_scan_pics[s_scan_npics++];
    memset(it, 0, sizeof(*it));
    snprintf(it->path, sizeof(it->path), "%s", path);
    snprintf(it->dir_path, sizeof(it->dir_path), "%s", dir_path);
    it->folder_idx = fidx;
    int stem = (int)(dot - name);
    if (stem >= (int)sizeof(it->title))
        stem = sizeof(it->title) - 1;
    snprintf(it->title, sizeof(it->title), "%.*s", stem, name);
    char ext[8];
    int k = 0;
    for (const char *e = dot + 1; *e && k < 5; e++)
        ext[k++] = (*e >= 'a' && *e <= 'z') ? *e - 32 : *e;
    ext[k] = 0;
    snprintf(it->sub, sizeof(it->sub), "%s", ext);
    s_scan_folders[fidx].count++;
}

static void scan_pic_dir(const char *dir, const char *folder_name, u8 storage, int depth)
{
    SceUID d = sceIoDopen(dir);
    if (d < 0)
        return;
    SceIoDirent ent;
    char path[256];
    int fidx = -1;
    memset(&ent, 0, sizeof(ent));
    /* Never stop early on stored-path caps: always enumerate subdirs and count every image.
     * Never stat or open individual image files during scanning. */
    while (!s_media_quit && sceIoDread(d, &ent) > 0) {
        if (ent.d_name[0] != '.' && snprintf(path, sizeof(path), "%s/%s", dir, ent.d_name) < (int)sizeof(path)) {
            if (FIO_S_ISDIR(ent.d_stat.st_mode)) {
                if (depth < 2)
                    scan_pic_dir(path, ent.d_name, storage, depth + 1);
            } else {
                const char *dot = strrchr(ent.d_name, '.');
                if (dot && dot != ent.d_name && img_is_supported_ext(ent.d_name)) {
                    if (fidx < 0)
                        fidx = add_scan_folder(dir, folder_name, storage);
                    if (fidx >= 0)
                        add_pic(path, dir, ent.d_name, dot, fidx);
                }
            }
        }
        memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(d);
}

static void scan_pics(void)
{
    static const char *const dirs[] = { "PICTURE", "PSP/PHOTO", "PSP/SCREENSHOT" };
    static const char *const root_names[] = { "PICTURE", "PHOTO", "SCREENSHOT" };
    for (int d = 0; d < 2; d++) {
        if (d == 0 && sys_ms_is_ef())
            continue;
        const char *dev = d == 0 ? "ms0:" : "ef0:";
        u8 storage = d == 0 ? PIC_DEV_MS0 : PIC_DEV_EF0;
        for (int k = 0; k < 3; k++) {
            char root[64];
            snprintf(root, sizeof(root), "%s/%s", dev, dirs[k]);
            scan_pic_dir(root, root_names[k], storage, 0);
        }
    }
    if (s_scan_nfolders > 1)
        qsort(s_scan_folders, (size_t)s_scan_nfolders, sizeof(*s_scan_folders), cmp_pic_folder);

    /* Flag folders whose display name exists on both ms0: and ef0: */
    for (int i = 0; i < s_scan_nfolders; i++) {
        for (int j = i + 1; j < s_scan_nfolders; j++) {
            if (s_scan_folders[i].storage != s_scan_folders[j].storage &&
                !strcasecmp(s_scan_folders[i].name, s_scan_folders[j].name)) {
                s_scan_folders[i].dup_name = 1;
                s_scan_folders[j].dup_name = 1;
            }
        }
    }

    int remap[MAX_PIC_FOLDERS];
    for (int i = 0; i < MAX_PIC_FOLDERS; i++)
        remap[i] = -1;
    for (int i = 0; i < s_scan_nfolders; i++) {
        if (s_scan_folders[i].scan_id >= 0 && s_scan_folders[i].scan_id < MAX_PIC_FOLDERS)
            remap[s_scan_folders[i].scan_id] = i;
        s_scan_folders[i].first = 0;
        s_scan_folders[i].count = 0;
    }
    for (int i = 0; i < s_scan_npics; i++) {
        int oid = s_scan_pics[i].folder_idx;
        s_scan_pics[i].folder_idx = (oid >= 0 && oid < MAX_PIC_FOLDERS) ? remap[oid] : -1;
    }
    if (s_scan_npics > 1)
        qsort(s_scan_pics, (size_t)s_scan_npics, sizeof(*s_scan_pics), cmp_pic);

    /* Build contiguous [first, first + count) slices in s_scan_pics[] */
    for (int i = 0; i < s_scan_npics; i++) {
        int fi = s_scan_pics[i].folder_idx;
        if (fi >= 0 && fi < s_scan_nfolders) {
            if (s_scan_folders[fi].count == 0)
                s_scan_folders[fi].first = i;
            s_scan_folders[fi].count++;
        }
    }
}

int ui_pic_count(void) { return s_npics; }
const char *ui_pic_path(int i) { return i >= 0 && i < s_npics ? s_pics[i].path : ""; }

static Texture *pic_active_tex(const Ui *ui)
{
    return ui->pic_gif ? gif_player_texture(ui->pic_gif) : ui->pic_tex;
}

static void pic_clear_tex(Ui *ui)
{
    if (ui->pic_gif) {
        gif_player_close(ui->pic_gif);
        ui->pic_gif = NULL;
    }
    if (ui->pic_tex) {
        tex_free(ui->pic_tex);
        ui->pic_tex = NULL;
    }
    ui->pic_tex_for = -1;
    ui->pic_src_w = ui->pic_src_h = 0;
    ui->pic_err[0] = 0;
    ui->pic_notice[0] = 0;
    ui->pic_drawn = 0;
}

static void set_pic_wallpaper(Ui *ui, const char *path)
{
    if (strlen(path) >= sizeof(g_wallpaper)) {
        sound_play(SND_ERROR);
        return;
    }
    snprintf(g_wallpaper, sizeof(g_wallpaper), "%s", path);
    config_save(g_data_dir);
    ui_toast(ui, L(S_WALLPAPER_SET));
    sound_play(SND_TOAST);
}

static void update_pictures(Ui *ui, const UiInput *in, float dt)
{
    u32 confirm = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    u32 back_btn = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;

    if (s_npic_folders <= 0) {
        ui->pic_folder = -1;
        ui->pic_folder_path[0] = 0;
        ui->pic_viewing = 0;
        pic_clear_tex(ui);
        if (ui->intro >= 1 && (in->pressed & back_btn)) {
            switch_tab(ui, g_tab_media ? TAB_MEDIA : TAB_GAMES);
            sound_play(SND_BACK);
        }
        return;
    }

    if (ui->pic_folder >= s_npic_folders) {
        ui->pic_folder = -1;
        ui->pic_folder_path[0] = 0;
        ui->pic_viewing = 0;
        pic_clear_tex(ui);
    }

    /* --- Folder cards screen (pic_folder < 0) --- */
    if (ui->pic_folder < 0) {
        int total = s_npic_folders;
        if (ui->pic_folder_sel >= total)
            ui->pic_folder_sel = total - 1;
        if (ui->pic_folder_sel < 0)
            ui->pic_folder_sel = 0;

        if (ui->intro >= 1 && (in->pressed & back_btn)) {
            switch_tab(ui, g_tab_media ? TAB_MEDIA : TAB_GAMES);
            sound_play(SND_BACK);
            return;
        }
        int move = step_input(ui, in, dt, 1);
        if (move && total > 1) {
            int next = ui->pic_folder_sel;
            if (move == 2 || move == -2) {
                int rows = (total + PGRID_COLS - 1) / PGRID_COLS;
                int r = ui->pic_folder_sel / PGRID_COLS;
                int c = ui->pic_folder_sel % PGRID_COLS;
                r = step_wrap(ui, r, move > 0 ? 1 : -1, rows);
                next = r * PGRID_COLS + c;
                if (next >= total)
                    next = total - 1;
            } else {
                next = step_wrap(ui, ui->pic_folder_sel, move, total);
            }
            if (next != ui->pic_folder_sel) {
                ui->pic_folder_sel = next;
                sound_play(SND_MOVE);
            }
        }
        int row = ui->pic_folder_sel / PGRID_COLS;
        int max_row = (total - 1) / PGRID_COLS;
        if (row < ui->pic_folder_target)
            ui->pic_folder_target = row;
        if (row > ui->pic_folder_target + PGRID_VIS_ROWS - 1)
            ui->pic_folder_target = row - (PGRID_VIS_ROWS - 1);
        int max_top = max_row - (PGRID_VIS_ROWS - 1);
        if (max_top < 0)
            max_top = 0;
        if (ui->pic_folder_target > max_top)
            ui->pic_folder_target = max_top;
        if (ui->pic_folder_target < 0)
            ui->pic_folder_target = 0;
        ui->pic_folder_scroll = approach(ui->pic_folder_scroll, (float)ui->pic_folder_target, 14.0f, dt);

        if (ui->intro >= 1 && (in->pressed & confirm)) {
            const PicFolder *f = &s_pic_folders[ui->pic_folder_sel];
            ui->pic_folder = ui->pic_folder_sel;
            snprintf(ui->pic_folder_path, sizeof(ui->pic_folder_path), "%s", f->dir_path);
            ui->pic_sel = 0;
            ui->pic_target = 0;
            ui->pic_scroll = 0.0f;
            ui->pic_still = 0.0f;
            ui->pic_viewing = 0;
            pic_clear_tex(ui);
            sound_play(SND_DETAIL_IN);
        }
        return;
    }

    /* --- Inside open folder (pic_folder >= 0) --- */
    int was_drawn = ui->pic_drawn;
    ui->pic_drawn = 0;
    const PicFolder *folder = &s_pic_folders[ui->pic_folder];
    int n = folder->count;
    if (n <= 0) {
        ui->pic_viewing = 0;
        ui->pic_sel = 0;
        ui->pic_target = 0;
        ui->pic_scroll = 0.0f;
        pic_clear_tex(ui);
        if (ui->intro >= 1 && (in->pressed & back_btn)) {
            ui->pic_folder = -1;
            ui->pic_folder_path[0] = 0;
            sound_play(SND_DETAIL_OUT);
        }
        return;
    }
    if (ui->pic_sel >= n)
        ui->pic_sel = n - 1;
    if (ui->pic_sel < 0)
        ui->pic_sel = 0;

    if (ui->pic_viewing) {
        if (in->pressed & ~(PSP_CTRL_CIRCLE | PSP_CTRL_CROSS))
            ui->fs_hud = 3.2f;
        else
            ui->fs_hud = fmaxf(0.0f, ui->fs_hud - dt);
        int dir = 0;
        if (in->pressed & (PSP_CTRL_RTRIGGER | PSP_CTRL_RIGHT))
            dir = 1;
        else if (in->pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_LEFT))
            dir = -1;
        if (dir && n > 1) {
            ui->pic_sel = (ui->pic_sel + dir + n) % n;
            ui->pic_still = 1.0f;
            sound_play(SND_TILE);
        }
        if (in->pressed & PSP_CTRL_SQUARE)
            set_pic_wallpaper(ui, s_pics[folder->first + ui->pic_sel].path);
        else if (in->pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS)) {
            ui->pic_viewing = 0;
            sound_play(SND_CLOSE);
        }
    } else {
        if (ui->intro >= 1 && (in->pressed & back_btn)) {
            ui->pic_folder = -1;
            ui->pic_folder_path[0] = 0;
            ui->pic_viewing = 0;
            pic_clear_tex(ui);
            sound_play(SND_DETAIL_OUT);
            return;
        }
        int lr = (in->pressed & PSP_CTRL_RTRIGGER) ? 1 : (in->pressed & PSP_CTRL_LTRIGGER) ? -1 : 0;
        if (lr && n > 1) {
            ui->pic_sel = (ui->pic_sel + lr + n) % n;
            ui->pic_still = 0.0f;
            sound_play(SND_TILE);
        }
        UiInput vert = *in;
        vert.held &= ~(PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
        vert.lx = 128;
        int move = step_input(ui, &vert, dt, 1);
        if (move) {
            int next = step_wrap(ui, ui->pic_sel, move / 2, n);
            if (next != ui->pic_sel) {
                ui->pic_sel = next;
                ui->pic_still = 0;
                sound_play(SND_MOVE);
            }
        }
        if (ui->intro >= 1) {
            int abs_idx = folder->first + ui->pic_sel;
            if (in->pressed & confirm) {
                if (ui->pic_tex_for == abs_idx && !pic_active_tex(ui)) {
                    ui_toast(ui, ui->pic_err[0] ? ui->pic_err : L(S_PIC_TOO_LARGE));
                    sound_play(SND_ERROR);
                } else {
                    ui->pic_viewing = 1;
                    ui->fs_hud = 3.2f;
                    ui->pic_still = 1.0f;
                    sound_play(SND_OPEN);
                }
            } else if (in->pressed & PSP_CTRL_SQUARE) {
                if (ui->pic_tex_for == abs_idx && !pic_active_tex(ui)) {
                    ui_toast(ui, ui->pic_err[0] ? ui->pic_err : L(S_PIC_TOO_LARGE));
                    sound_play(SND_ERROR);
                } else {
                    set_pic_wallpaper(ui, s_pics[abs_idx].path);
                }
            }
        }
    }

    if (ui->pic_sel < ui->pic_target)
        ui->pic_target = ui->pic_sel;
    if (ui->pic_sel > ui->pic_target + MROWS - 1)
        ui->pic_target = ui->pic_sel - (MROWS - 1);
    if (ui->pic_target > n - MROWS)
        ui->pic_target = n > MROWS ? n - MROWS : 0;
    if (ui->pic_target < 0)
        ui->pic_target = 0;
    ui->pic_scroll = approach(ui->pic_scroll, ui->pic_target, 14.0f, dt);

    int abs_idx = folder->first + ui->pic_sel;
    if (ui->pic_gif && ui->pic_tex_for != abs_idx) {
        gif_player_close(ui->pic_gif);
        ui->pic_gif = NULL;
    }
    ui->pic_still += dt;
    if (ui->pic_tex_for != abs_idx && (ui->pic_still >= 0.14f || ui->pic_viewing)) {
        ImageLoadInfo info;
        char fallback_msg[96] = "";
        pic_clear_tex(ui);
        ui->pic_gif = gif_player_open(s_pics[abs_idx].path, &info, fallback_msg, (int)sizeof(fallback_msg));
        if (!ui->pic_gif) {
            ui->pic_tex = img_load_texture_file(s_pics[abs_idx].path, SCREEN_W, SCREEN_H, GU_PSM_8888, &info);
            if (ui->pic_tex && fallback_msg[0]) {
                snprintf(ui->pic_notice, sizeof(ui->pic_notice), "%s", fallback_msg);
                ui_toast(ui, ui->pic_notice);
            }
        }
        ui->pic_tex_for = abs_idx;
        ui->pic_src_w = info.src_w;
        ui->pic_src_h = info.src_h;
        snprintf(ui->pic_err, sizeof(ui->pic_err), "%s", info.reason);
        ui->pic_fade = 0;
        if (!pic_active_tex(ui) && ui->pic_viewing) {
            ui->pic_viewing = 0;
            ui_toast(ui, ui->pic_err[0] ? ui->pic_err : L(S_PIC_TOO_LARGE));
            sound_play(SND_ERROR);
        }
    }
    if (ui->pic_gif && was_drawn)
        gif_player_update(ui->pic_gif, dt);
    if (pic_active_tex(ui))
        ui->pic_fade = clampf(ui->pic_fade + dt * 5.0f, 0, 1);
}

/* --- videofliken (TAB_VIDEO) och sökfliken (TAB_SEARCH) --- */

#define MAX_VIDS 300
#define VID_PREVIEW 10000 /* förhandsvisningens index för video i (spelen har 0..antal-1) */
/* MP4 spelas bara i XMB (issue #38) – psp5 visar den med sin .THM-bild. UMD Video (issue #27):
 * ISO:n monteras och spelas i XMB, en skiva i enheten spelas också där. */
enum { VID_PMF, VID_MP4, VID_UMD_ISO, VID_UMD_DISC };
typedef struct {
    Entry entry;
    char title[72];
    char sub[48];
    u8 kind; /* VID_* */
} VidItem;

static VidItem *s_vids, *s_scan_vids;
static int s_nvids, s_vids_cap, s_scan_nvids, s_scan_vids_cap;

static void add_vid_item(const Entry *e, const char *title, const char *sub, int kind)
{
    if (s_scan_nvids >= MAX_VIDS)
        return;
    if (s_scan_nvids >= s_scan_vids_cap) {
        int ncap = s_scan_vids_cap ? s_scan_vids_cap * 2 : 32;
        VidItem *p = realloc(s_scan_vids, ncap * sizeof(*s_scan_vids));
        if (!p)
            return;
        s_scan_vids = p;
        s_scan_vids_cap = ncap;
    }
    VidItem *it = &s_scan_vids[s_scan_nvids++];
    it->entry = *e;
    snprintf(it->title, sizeof(it->title), "%s", title);
    snprintf(it->sub, sizeof(it->sub), "%s", sub);
    it->kind = kind;
}

static void scan_vid_dir(const char *dir, const char *folder, int depth)
{
    SceUID d = sceIoDopen(dir);
    if (d < 0)
        return;
    SceIoDirent ent;
    char path[160];
    memset(&ent, 0, sizeof(ent));
    while (!s_media_quit && sceIoDread(d, &ent) > 0 && s_scan_nvids < MAX_VIDS) {
        if (ent.d_name[0] != '.' && snprintf(path, sizeof(path), "%s/%s", dir, ent.d_name) < (int)sizeof(path)) {
            if (FIO_S_ISDIR(ent.d_stat.st_mode)) {
                if (depth < 2)
                    scan_vid_dir(path, ent.d_name, depth + 1);
            } else if (ent.d_stat.st_size > 2048) {
                const char *dot = strrchr(ent.d_name, '.');
                int mp4 = dot && !strcasecmp(dot, ".mp4");
                if (dot && dot != ent.d_name && (mp4 || !strcasecmp(dot, ".pmf") || !strcasecmp(dot, ".mps"))) {
                    Entry e;
                    memset(&e, 0, sizeof(e));
                    e.type = ENTRY_HOMEBREW;
                    snprintf(e.path, sizeof(e.path), "%s", path);
                    e.vid_offset = 0;
                    e.vid_size = mp4 ? 0 : (u32)ent.d_stat.st_size; /* 0: förhandsvisningen rör den inte */
                    int stem = (int)(dot - ent.d_name);
                    if (stem >= (int)sizeof(e.title))
                        stem = sizeof(e.title) - 1;
                    snprintf(e.title, sizeof(e.title), "%.*s", stem, ent.d_name);
                    char sub[48];
                    snprintf(sub, sizeof(sub), "%s  ·  %s", folder && folder[0] ? folder : "VIDEO", mp4 ? "MP4" : "PMF");
                    add_vid_item(&e, e.title, sub, mp4 ? VID_MP4 : VID_PMF);
                }
            }
        }
        memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(d);
}

#ifndef PSP5_ARK4
/* UMD Video-ISO:er i <dev>/ISO/VIDEO (som ARK:s XMB-stöd, core/vshctrl/virtual_mp4.c: bara .iso).
 * Titeln och ikonen ur skivans UMD_VIDEO (eller UMD_AUDIO). ISO:er utan dem hoppas över. */
static void scan_umd_video_isos(const char *dev)
{
    char dir[32];
    snprintf(dir, sizeof(dir), "%s/ISO/VIDEO", dev);
    SceUID d = sceIoDopen(dir);
    if (d < 0)
        return;
    SceIoDirent ent;
    memset(&ent, 0, sizeof(ent));
    while (!s_media_quit && sceIoDread(d, &ent) > 0 && s_scan_nvids < MAX_VIDS) {
        const char *dot = strrchr(ent.d_name, '.');
        Entry e;
        memset(&e, 0, sizeof(e));
        if (FIO_S_ISDIR(ent.d_stat.st_mode) || !dot || dot == ent.d_name || strcasecmp(dot, ".iso") ||
            snprintf(e.path, sizeof(e.path), "%s/%s", dir, ent.d_name) >= (int)sizeof(e.path)) {
            memset(&ent, 0, sizeof(ent));
            continue;
        }
        IsoReader r;
        if (iso_open(&r, e.path) >= 0) {
            static const char *const roots[2] = { "UMD_VIDEO", "UMD_AUDIO" };
            for (int k = 0; k < 2; k++) {
                char part[40];
                IsoFile f;
                snprintf(part, sizeof(part), "%s/PLAYLIST.UMD", roots[k]);
                if (!iso_find(&r, part, &f))
                    continue;
                e.type = ENTRY_ISO; /* ikonen läses ur ISO:n (art_load_icon) */
                int stem = (int)(dot - ent.d_name);
                if (stem >= (int)sizeof(e.title))
                    stem = sizeof(e.title) - 1;
                snprintf(e.title, sizeof(e.title), "%.*s", stem, ent.d_name);
                snprintf(part, sizeof(part), "%s/PARAM.SFO", roots[k]);
                u32 sfo_size = 0;
                u8 *sfo = iso_load(&r, part, &sfo_size, 64 * 1024);
                if (sfo) {
                    entry_read_sfo(&e, sfo, sfo_size); /* en tom TITLE behåller filnamnet */
                    free(sfo);
                }
                snprintf(part, sizeof(part), "%s/ICON0.PNG", roots[k]);
                if (iso_find(&r, part, &f)) {
                    e.icon_offset = f.offset;
                    e.icon_size = f.size;
                }
                const ScePspDateTime *t = &ent.d_stat.sce_st_mtime;
                e.file_size = (u32)ent.d_stat.st_size;
                e.file_time = ((t->year - 1980) << 26) | (t->month << 22) | (t->day << 17) | (t->hour << 12) |
                              (t->minute << 6) | t->second; /* ikonens cache följer filen */
                add_vid_item(&e, e.title, "ISO/VIDEO  ·  UMD Video", VID_UMD_ISO);
                break;
            }
            iso_close(&r);
        }
        memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(d);
}
#endif

static void scan_videos(void)
{
    /* som XMB:s Video: VIDEO och MP_ROOT (100MNV01, 101ANV01) */
    static const char *const dirs[] = { "VIDEO", "PSP/VIDEO", "MP_ROOT" };
    for (int d = 0; d < 2; d++) {
        if (d == 0 && sys_ms_is_ef())
            continue;
        const char *dev = d == 0 ? "ms0:" : "ef0:";
        for (int k = 0; k < 3; k++) {
            char root[64];
            snprintf(root, sizeof(root), "%s/%s", dev, dirs[k]);
            scan_vid_dir(root, "VIDEO", 0);
        }
#ifndef PSP5_ARK4
        scan_umd_video_isos(dev);
#endif
    }
    /* UMD Video-skivan i enheten (umd.c har redan läst titeln) */
    char title[128];
    if (s_scan_nvids < MAX_VIDS && umd_video(title, sizeof(title))) {
        Entry e;
        memset(&e, 0, sizeof(e));
        e.type = ENTRY_UMD;
        snprintf(e.path, sizeof(e.path), "%s", UMD_ROOT);
        snprintf(e.title, sizeof(e.title), "%s", title);
        add_vid_item(&e, e.title, "UMD  ·  UMD Video", VID_UMD_DISC);
    }
}

/* --- bilder och videor läses in i en egen tråd ---
 * Katalogläsningen på huvudtråden fick flikbytet med L/R (Media) och inställningarna att hänga
 * på PSP Go med ARK 5.2.0 (issue #41). Tråden fyller s_scan_* efter musikskanningen – en
 * katalogläsning i taget – och huvudtråden byter in listorna i media_poll när den är klar. */
static SceUID s_media_th = -1;
static volatile int s_media_done; /* tråden är klar: s_scan_* väntar på huvudtråden */
static int s_media_loaded;        /* listorna har lästs in minst en gång sedan start */

static int media_thread(SceSize args, void *argp)
{
    while (!s_media_quit && music_scanning())
        sceKernelDelayThread(100 * 1000);
    scan_pics();
    scan_videos();
    s_media_done = 1;
    return 0;
}

static void media_thread_end(void)
{
    if (s_media_th < 0)
        return;
    sceKernelWaitThreadEnd(s_media_th, NULL);
    sceKernelDeleteThread(s_media_th);
    s_media_th = -1;
}

void ui_media_stop(void)
{
    s_media_quit = 1;
    media_thread_end();
}

/* Varje bildruta: byter in färdiga listor och startar en ny skanning när det behövs */
static void media_poll(Ui *ui)
{
    if (s_media_done) {
        media_thread_end();
        s_media_done = 0;
        s_media_loaded = 1;
        char keep_pic_path[256] = "";
        if (ui && ui->pic_tex_for >= 0 && ui->pic_tex_for < s_npics && (ui->pic_tex || ui->pic_gif))
            snprintf(keep_pic_path, sizeof(keep_pic_path), "%s", s_pics[ui->pic_tex_for].path);
        /* spelens ICON1.PMF-videor listas inte – Videor är för egna filer (issue #43) */
        free(s_pics);
        s_pics = s_scan_pics;
        s_npics = s_scan_npics;
        s_pics_cap = s_scan_pics_cap;
        free(s_pic_folders);
        s_pic_folders = s_scan_folders;
        s_npic_folders = s_scan_nfolders;
        s_pic_folders_cap = s_scan_folders_cap;
        free(s_vids);
        s_vids = s_scan_vids;
        s_nvids = s_scan_nvids;
        s_vids_cap = s_scan_vids_cap;
        s_scan_pics = NULL;
        s_scan_folders = NULL;
        s_scan_vids = NULL;
        s_scan_npics = s_scan_pics_cap = 0;
        s_scan_nfolders = s_scan_folders_cap = 0;
        s_scan_nvids = s_scan_vids_cap = 0;

        /* Re-match open picture folder by dir_path and clamp selection */
        if (ui) {
            tex_free(ui->vid_thumb);
            ui->vid_thumb = NULL;
            ui->vid_thumb_for = -1;
            if (ui->pic_folder >= 0 && ui->pic_folder_path[0]) {
                int found = -1;
                for (int g = 0; g < s_npic_folders; g++) {
                    if (!strcasecmp(s_pic_folders[g].dir_path, ui->pic_folder_path)) {
                        found = g;
                        break;
                    }
                }
                ui->pic_folder = found;
                if (found >= 0) {
                    int fc = s_pic_folders[found].count;
                    if (fc > 0) {
                        if (ui->pic_sel >= fc)
                            ui->pic_sel = fc - 1;
                        if (ui->pic_sel < 0)
                            ui->pic_sel = 0;
                    } else {
                        ui->pic_viewing = 0;
                        ui->pic_sel = 0;
                    }
                } else {
                    ui->pic_folder = -1;
                    ui->pic_folder_path[0] = 0;
                    ui->pic_viewing = 0;
                    ui->pic_sel = 0;
                }
            } else {
                ui->pic_folder = -1;
            }
            if (ui->pic_folder_sel >= s_npic_folders)
                ui->pic_folder_sel = s_npic_folders > 0 ? s_npic_folders - 1 : 0;
            if (ui->pic_folder_sel < 0)
                ui->pic_folder_sel = 0;
            int kept = 0;
            if (keep_pic_path[0] && ui->pic_folder >= 0 && ui->pic_folder < s_npic_folders) {
                int base = s_pic_folders[ui->pic_folder].first;
                int cnt = s_pic_folders[ui->pic_folder].count;
                for (int i = 0; i < cnt; i++) {
                    if (!strcasecmp(s_pics[base + i].path, keep_pic_path)) {
                        ui->pic_sel = i;
                        ui->pic_tex_for = base + i;
                        kept = 1;
                        break;
                    }
                }
            }
            if (!kept)
                pic_clear_tex(ui);
        }
    }
    static int again, umd_gen = -1;
    again |= osd_take_screenshot_done(); /* en ny skärmbild ska synas i Bilder */
    if (umd_gen != umd_video_generation()) { /* UMD Video-skivan sattes i eller togs ut */
        if (umd_gen >= 0)
            again = 1;
        umd_gen = umd_video_generation();
    }
    if (s_media_th < 0 && (!s_media_loaded || again)) {
        again = 0;
        s_media_quit = 0;
        s_media_th = sceKernelCreateThread("psp5_media", media_thread, 0x30, 0x8000, PSP_THREAD_ATTR_USER, NULL);
        if (s_media_th >= 0 && sceKernelStartThread(s_media_th, 0, NULL) < 0) {
            sceKernelDeleteThread(s_media_th);
            s_media_th = -1;
        }
        if (s_media_th < 0)
            s_media_loaded = 1; /* ingen tråd: tomma listor hellre än ett nytt försök varje bildruta */
    }
}

/* Avslutar skanningen och glömmer listorna – nästa start läser in dem på nytt (t.ex. efter USB) */
static void media_free(void)
{
    s_media_quit = 1;
    media_thread_end();
    s_media_done = s_media_loaded = 0;
    free(s_pics);
    s_pics = NULL;
    s_npics = s_pics_cap = 0;
    free(s_pic_folders);
    s_pic_folders = NULL;
    s_npic_folders = s_pic_folders_cap = 0;
    free(s_vids);
    s_vids = NULL;
    s_nvids = s_vids_cap = 0;
    free(s_scan_pics);
    free(s_scan_folders);
    free(s_scan_vids);
    s_scan_pics = NULL;
    s_scan_folders = NULL;
    s_scan_vids = NULL;
    s_scan_npics = s_scan_pics_cap = 0;
    s_scan_nfolders = s_scan_folders_cap = 0;
    s_scan_nvids = s_scan_vids_cap = 0;
}

static int media_loading(void) { return !s_media_loaded; }

static int video_player_open_media(Ui *ui)
{
    int count = 0, selected = -1;
    for (int i = 0; i < s_nvids; i++) {
        if (s_vids[i].kind == VID_MP4) {
            if (i == ui->vid_sel)
                selected = count;
            count++;
        }
    }
    if (count <= 0 || selected < 0)
        return 0;

    VideoEntry *entries = calloc((size_t)count, sizeof(*entries));
    if (!entries) {
        ui_toast(ui, L(S_VID_MEMORY));
        return 0;
    }
    for (int i = 0, j = 0; i < s_nvids; i++) {
        if (s_vids[i].kind != VID_MP4)
            continue;
        entries[j].name = s_vids[i].title;
        entries[j].path = s_vids[i].entry.path;
        j++;
    }

    /* The preview's MPEG and audio workers must be gone before the player starts. */
    preview_stop();
    VideoPlayer *player = videoplay_open_list(entries, count, selected);
    if (!player) {
        ui_toast(ui, videoplay_open_error());
        free(entries);
        return 0;
    }
    ui->video_entries = entries;
    ui->video_entry_count = count;
    ui->video_player = player;
    ui->video_player_skip_input = 1;
    ui->vid_viewing = 1;
    return 1;
}

static void update_videos(Ui *ui, const UiInput *in, float dt)
{
    int n = s_nvids;
    if (ui->vid_sel >= n)
        ui->vid_sel = n > 0 ? n - 1 : 0;
    u32 back_btn = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
    if (!n) {
        ui->vid_viewing = 0;
        if (ui->intro >= 1 && (in->pressed & back_btn)) {
            switch_tab(ui, g_tab_media ? TAB_MEDIA : TAB_GAMES);
            sound_play(SND_BACK);
        }
        return;
    }

    if (ui->vid_viewing) {
        if (in->pressed & ~(PSP_CTRL_CIRCLE | PSP_CTRL_CROSS))
            ui->fs_hud = 3.2f;
        else
            ui->fs_hud = fmaxf(0.0f, ui->fs_hud - dt);
        int dir = (in->pressed & PSP_CTRL_RIGHT) ? 1 : (in->pressed & PSP_CTRL_LEFT) ? -1 : 0;
        if (dir) {
            ui->vid_sel = (ui->vid_sel + dir + n) % n;
            ui->vid_still = 1.0f;
            sound_play(SND_TILE);
        }
        if (in->pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS)) {
            ui->vid_viewing = 0;
            sound_play(SND_CLOSE);
        }
    } else {
        if (ui->intro >= 1 && (in->pressed & back_btn)) {
            switch_tab(ui, g_tab_media ? TAB_MEDIA : TAB_GAMES);
            sound_play(SND_BACK);
            return;
        }
        UiInput vert = *in;
        vert.held &= ~(PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
        vert.lx = 128;
        int move = step_input(ui, &vert, dt, 1);
        if (move) {
            int next = step_wrap(ui, ui->vid_sel, move / 2, n);
            if (next != ui->vid_sel) {
                ui->vid_sel = next;
                ui->vid_still = 0;
                sound_play(SND_MOVE);
            }
        }
        u32 confirm = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
        if (ui->intro >= 1 && (in->pressed & confirm) && ui->cc_leave <= 0) {
            const VidItem *v = &s_vids[ui->vid_sel];
            if (v->kind == VID_MP4) {
                if (video_player_open_media(ui))
                    sound_play(SND_OPEN);
                else
                    sound_play(SND_MSG_TOAST);
            } else if (v->kind == VID_UMD_ISO || v->kind == VID_UMD_DISC) {
                /* spelas i XMB: ISO:n monteras först (main.c, SA_UMD_VIDEO), skivan sitter redan i */
                snprintf(ui->umd_video_path, sizeof(ui->umd_video_path), "%s", v->entry.path);
                if (v->kind == VID_UMD_ISO) {
                    ui->umd_video_confirm = 1;
                    ui->umd_video_confirm_sel = 1; /* default to Cancel */
                    sound_play(SND_OPEN);
                } else {
                    ui->cc_action = SA_XMB;
                    ui->cc_leave = 0.001f; /* tona till svart, sedan UI_ACTION (update_cc) */
                    sound_play(SND_SELECT);
                }
            } else {
                ui->vid_viewing = 1;
                ui->fs_hud = 3.2f;
                ui->vid_still = 1.0f;
                sound_play(SND_OPEN);
            }
        }
    }

    if (ui->vid_sel < ui->vid_target)
        ui->vid_target = ui->vid_sel;
    if (ui->vid_sel > ui->vid_target + MROWS - 1)
        ui->vid_target = ui->vid_sel - (MROWS - 1);
    ui->vid_scroll = approach(ui->vid_scroll, ui->vid_target, 14.0f, dt);
    ui->vid_still += dt;

    /* MP4: bilden XMB visar, <namn>.THM bredvid filen */
    if (ui->vid_thumb_for != ui->vid_sel && ui->vid_still >= 0.14f) {
        tex_free(ui->vid_thumb);
        ui->vid_thumb = NULL;
        ui->vid_thumb_for = ui->vid_sel;
        const VidItem *v = &s_vids[ui->vid_sel];
        const char *p = v->entry.path, *dot = strrchr(p, '.');
        if (v->kind == VID_MP4 && dot) {
            char thm[sizeof(s_vids[0].entry.path) + 4];
            snprintf(thm, sizeof(thm), "%.*s.THM", (int)(dot - p), p);
            ui->vid_thumb = art_load_wallpaper(thm);
        } else if (v->kind == VID_UMD_ISO && v->entry.icon_size) {
            ui->vid_thumb = art_load_icon(&v->entry, NULL);
        } else if (v->kind == VID_UMD_DISC) {
            ui->vid_thumb = art_load_icon_file(UMD_ROOT "UMD_VIDEO/ICON0.PNG");
        }
    }
}

/* Sök: tangentbord i rutnät (7 per rad: A–Z, mellanslag, ⌫, siffror) + direktfiltrerade spel och appar */
#define SEARCH_KEYS "ABCDEFGHIJKLMNOPQRSTUVWXYZ <1234567890"
#define SEARCH_KEY_COUNT 38
#define SEARCH_COLS 7
#define SEARCH_ROWS 5

static int match_ci(const char *hay, const char *needle)
{
    if (!needle[0])
        return 1;
    int nlen = strlen(needle);
    for (const char *p = hay; *p; p++)
        if (!strncasecmp(p, needle, nlen))
            return 1;
    return 0;
}

static int collect_search(const Ui *ui, int *out, int max_out)
{
    const LoaderView *v = &ui->views[TAB_LIBRARY];
    int n = 0;
    for (int p = 0; p < v->count && n < max_out; p++) {
        const Entry *e = &ui->list->items[v->idx[p]];
        if (match_ci(e->title, ui->search_query) || match_ci(e->game_id, ui->search_query))
            out[n++] = v->idx[p];
    }
    return n;
}

static int s_search_hits[512];
static int s_search_nhits;
static char s_search_q_cached[48];
static int s_search_cnt_cached = -1, s_search_cat_cached = -1;
static u32 s_search_gen_cached;

static int collect_search_cached(const Ui *ui, const int **out)
{
    const LoaderView *v = &ui->views[TAB_LIBRARY];
    if (s_search_list_cached != ui->list || s_search_cnt_cached != v->count ||
        s_search_cat_cached != ui->cat[TAB_LIBRARY] || s_search_gen_cached != s_list_gen ||
        strcmp(s_search_q_cached, ui->search_query) != 0) {
        s_search_nhits = collect_search(ui, s_search_hits, 512);
        snprintf(s_search_q_cached, sizeof(s_search_q_cached), "%s", ui->search_query);
        s_search_list_cached = ui->list;
        s_search_cnt_cached = v->count;
        s_search_cat_cached = ui->cat[TAB_LIBRARY];
        s_search_gen_cached = s_list_gen;
    }
    *out = s_search_hits;
    return s_search_nhits;
}

static void launch_selected_game(Ui *ui, int from_popup);
static void request_launch(Ui *ui);

static void update_search(Ui *ui, const UiInput *in, float dt)
{
    const int *matches;
    int n = collect_search_cached(ui, &matches);
    if (ui->search_sel >= n)
        ui->search_sel = n > 0 ? n - 1 : 0;

    int move = step_input(ui, in, dt, 1);
    if (ui->search_focus == 0) {
        /* ← → ↑ ↓ i rutnätet; → från högerkanten går till träffarna */
        int k = ui->search_key, col = k % SEARCH_COLS, next = k;
        if (move == -1 && col > 0)
            next = k - 1;
        else if (move == 1 && col < SEARCH_COLS - 1 && k + 1 < SEARCH_KEY_COUNT)
            next = k + 1;
        else if (move == 1 && n > 0) {
            ui->search_focus = 1;
            sound_play(SND_MOVE);
        } else if (move == -2 && k >= SEARCH_COLS)
            next = k - SEARCH_COLS;
        else if (move == 2 && k / SEARCH_COLS < (SEARCH_KEY_COUNT - 1) / SEARCH_COLS)
            next = k + SEARCH_COLS < SEARCH_KEY_COUNT ? k + SEARCH_COLS : SEARCH_KEY_COUNT - 1; /* kortare sista rad */
        if (next != k) {
            ui->search_key = next;
            sound_play(SND_MOVE);
        }
    } else {
        if (move == -1) {
            ui->search_focus = 0;
            sound_play(SND_MOVE);
        } else if ((move == -2 || move == 2) && n > 0) {
            int next = step_wrap(ui, ui->search_sel, move / 2, n);
            if (next != ui->search_sel) {
                ui->search_sel = next;
                sound_play(SND_MOVE);
            }
        }
    }

    if (ui->intro >= 1) {
        u32 confirm = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
        u32 back_btn = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
        u32 exit_btn = back_btn | (g_btn_triangle == 0 ? PSP_CTRL_TRIANGLE : 0);
        if (in->pressed & exit_btn) {
            int dest = tab_visible(ui->search_from) ? ui->search_from : TAB_GAMES;
            switch_tab(ui, dest);
            sound_play(SND_BACK);
            return;
        } else if (in->pressed & PSP_CTRL_SQUARE) {
            int len = strlen(ui->search_query);
            if (len > 0) {
                ui->search_query[len - 1] = 0;
                ui->search_sel = 0;
                ui->search_target = 0;
                sound_play(SND_BACK);
            } else {
                sound_play(SND_ERROR);
            }
        } else if ((in->pressed & confirm) ||
                   (g_btn_start == 1 && ui->search_focus == 1 && (in->pressed & PSP_CTRL_START))) {
            if (ui->search_focus == 0) {
                char ch = SEARCH_KEYS[ui->search_key];
                int len = strlen(ui->search_query);
                if (ch == '<') {
                    if (len > 0) {
                        ui->search_query[len - 1] = 0;
                        sound_play(SND_BACK);
                    } else {
                        sound_play(SND_ERROR);
                    }
                } else if (len + 1 < (int)sizeof(ui->search_query)) {
                    ui->search_query[len] = ch;
                    ui->search_query[len + 1] = 0;
                    sound_play(SND_TYPE);
                } else {
                    sound_play(SND_ERROR);
                }
                ui->search_sel = 0;
                ui->search_target = 0;
            } else if (n > 0) {
                if (ui->can_launch)
                    ui->search_launch_idx = matches[ui->search_sel];
                request_launch(ui);
            }
        }
    }

    if (ui->search_sel < ui->search_target)
        ui->search_target = ui->search_sel;
    if (ui->search_sel > ui->search_target + SEARCH_ROWS - 1)
        ui->search_target = ui->search_sel - (SEARCH_ROWS - 1);
    ui->search_scroll = approach(ui->search_scroll, ui->search_target, 14.0f, dt);
}

/* --- kategoriväljaren (SELECT) --- */

#define CAT_ROWS 7
#define CAT_ROW_H 26.0f

static void open_categories(Ui *ui)
{
    s_npick = 0;
    for (int c = 0; c <= s_ncat; c++)
        if (!c || s_cat_n[ui->tab][c])
            s_pick[s_npick++] = c;
    ui->cat_open = 1;
    ui->cat_sel = 0;
    for (int i = 0; i < s_npick; i++)
        if (s_pick[i] == ui->cat[ui->tab])
            ui->cat_sel = i;
    ui->cat_scroll = ui->cat_sel >= CAT_ROWS ? ui->cat_sel - CAT_ROWS + 1 : 0;
    ui->cat_still = 0;
    sound_play(SND_OPEN);
}

static void update_categories(Ui *ui, const UiInput *in, float dt)
{
    float anim_mul = g_reduce_motion ? 3.5f : 1.0f;
    ui->cat_anim = clampf(ui->cat_anim + (ui->cat_open ? 7 : -7) * anim_mul * dt, 0, 1);
    if (!ui->cat_open) {
        if (ui->cat_anim <= 0 && ui->cat_bg) { /* stängd: släpp bilden */
            tex_free(ui->cat_bg);
            ui->cat_bg = NULL;
            ui->cat_bg_for = -1;
        }
        return;
    }
    int move = step_input(ui, in, dt, 1);
    if ((move == 2 || move == -2) && s_npick > 0) {
        int next = step_wrap(ui, ui->cat_sel, move / 2, s_npick);
        if (next != ui->cat_sel) {
            ui->cat_sel = next;
            ui->cat_still = 0;
            sound_play(SND_MOVE);
        }
    }
    if (ui->cat_sel < ui->cat_scroll)
        ui->cat_scroll = ui->cat_sel;
    if (ui->cat_sel > ui->cat_scroll + CAT_ROWS - 1)
        ui->cat_scroll = ui->cat_sel - (CAT_ROWS - 1);

    /* mappens bg.png – när markeringen har stått still en stund (laddas sedan från cachen) */
    ui->cat_still += dt;
    if (ui->cat_still >= 0.2f && ui->cat_bg_for != ui->cat_sel) {
        tex_free(ui->cat_bg);
        ui->cat_bg = NULL;
        int c = s_pick[ui->cat_sel];
        if (c > 0 && s_cat_dir[c - 1][0]) {
            char path[sizeof(s_cat_dir[0]) + 8];
            snprintf(path, sizeof(path), "%s/bg.png", s_cat_dir[c - 1]);
            ui->cat_bg = art_load_wallpaper(path);
        }
        ui->cat_bg_for = ui->cat_sel;
        ui->cat_bg_fade = 0;
    }
    ui->cat_bg_fade = clampf(ui->cat_bg_fade + dt * 4 * anim_mul, 0, 1);

    u32 ok = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    u32 back = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
    if (in->pressed & ok) {
        ui->cat_open = 0;
        if (s_pick[ui->cat_sel] != ui->cat[ui->tab]) {
            ui->cat[ui->tab] = s_pick[ui->cat_sel];
            ui_relist(ui, 0, 0); /* markeringen står kvar om kortet finns i kategorin */
            ui->pos = ui->sel[ui->tab] + row_entry_offset(ui->tab, 0);
            ui->tab_anim = g_reduce_motion ? 1.0f : 0.0f;
        }
        sound_play(SND_SELECT);
    } else if (in->pressed & (back | PSP_CTRL_SELECT)) { /* SELECT igen stänger (issue #39) */
        ui->cat_open = 0;
        sound_play(SND_CLOSE);
    }
}

/* --- Control Center (HOME eller SELECT) --- */

/* [medhatk] Added CC_STANDBY to Control Center bar between Sleep and USB */
enum { CC_MUSIC, CC_SCREENSHOT, CC_SLEEP, CC_STANDBY, CC_USB, CC_FILES, CC_SETTINGS, CC_XMB, CC_RESTART, CC_OFF, CC_COUNT };

static const char *cc_label(int item)
{
    switch (item) {
    case CC_MUSIC:      return L(music_state() == MUSIC_PLAYING ? S_PAUSE : S_PLAY);
    case CC_SCREENSHOT: return L(S_SCREENSHOT);
    case CC_SLEEP:      return L(S_SLEEP);
    case CC_STANDBY:    return L(S_STANDBY); /* [medhatk] "Standby Screen" label */
    case CC_USB:        return L(S_USB_MODE);
    case CC_FILES:      return L(S_FILES);
    case CC_SETTINGS:   return L(S_SETTINGS);
    case CC_XMB:        return L(S_TO_XMB);
    case CC_RESTART:    return L(S_RESTART);
    }
    return L(S_SHUTDOWN);
}

#define CC_LEAVE 0.22f /* sekunder att tona till svart innan USB, filer, viloläge m.fl. */

void ui_open_cc(Ui *ui)
{
    ui->cc_open = 1;
    ui->cc_confirm = 0;
    ui->cc_pos = ui->cc_sel; /* markeringen står där den stod sist, utan att glida dit */
    ui->cc_label = 0;
    ui->qs_open = 0;
    qs_flush_cfw(ui);
    ui->menu_open = ui->cat_open = 0;
    stop_arrange(ui); /* en påbörjad flytt sparas som den står */
    sound_play(SND_SIDE_IN);
}

enum { QS_VOLUME, QS_BRIGHTNESS, QS_CPU, QS_MUSIC, QS_COUNT };

static void qs_flush_cfw(Ui *ui)
{
    if (!ui->qs_cfw_dirty)
        return;
    ui->qs_cfw_dirty = 0;
    ui->qs_save_timer = 0;
    if (sys_has_ark()) {
        char path[200];
        snprintf(path, sizeof(path), "%sSETTINGS.TXT", sys_ark_dir());
        arkcfg_save(path);
    }
}

static void qs_build_brightness(Ui *ui, int now)
{
    int max_lv = scePowerIsPowerOnline() > 0 ? 4 : 3;
    int n = 0;
    for (int i = 0; i < max_lv; i++)
        ui->qs_br_levels[n++] = i;
    if (now >= max_lv)
        ui->qs_br_levels[n++] = now;
    ui->qs_br_n = n;
    ui->qs_br_idx = 0;
    for (int i = 0; i < n; i++) {
        if (ui->qs_br_levels[i] == now)
            ui->qs_br_idx = i;
    }
}

static void qs_sync_hw(Ui *ui)
{
    int vol = sys_volume();
    ui->qs_vol = (vol >= 0 && vol <= 30) ? vol : -1;
    int br = sys_brightness();
    if (br >= 0 && br <= 100)
        qs_build_brightness(ui, br);
    else
        ui->qs_br_n = 0;
    if (!ui->qs_cfw_dirty) {
        char path[200];
        snprintf(path, sizeof(path), "%sSETTINGS.TXT", sys_ark_dir());
        arkcfg_load(path);
        int max_clk = sys_ark_version() == 4 ? CLOCK_333 : CLOCK_COUNT - 1;
        if (g_cfw.clock_game > max_clk)
            g_cfw.clock_game = max_clk;
    }
}

static void ui_open_qs(Ui *ui)
{
    ui->qs_open = 1;
    ui->qs_pos = ui->qs_sel;
    ui->qs_step_time = 0;
    ui->cc_open = ui->menu_open = ui->cat_open = 0;
    stop_arrange(ui);
    qs_sync_hw(ui);
    sound_play(SND_SIDE_IN);
}

static void update_qs(Ui *ui, const UiInput *in, float dt)
{
    float anim_mul = g_reduce_motion ? 3.5f : 1.0f;
    ui->qs_anim = clampf(ui->qs_anim + (ui->qs_open ? 5.5f : -8.0f) * anim_mul * dt, 0, 1);
    ui->qs_pos = approach(ui->qs_pos, ui->qs_sel, 18.0f, dt);
    if (ui->qs_step_time > 0)
        ui->qs_step_time -= dt;
    if (ui->qs_save_timer > 0 && (ui->qs_save_timer -= dt) <= 0)
        qs_flush_cfw(ui);
    if (!ui->qs_open)
        return;

    /* Sync with physical volume/brightness keys while drawer is open */
    int hv = sys_volume();
    if (hv >= 0 && hv <= 30)
        ui->qs_vol = hv;
    int hb = sys_brightness();
    if (hb >= 0 && hb <= 100 && (ui->qs_br_n == 0 || ui->qs_br_levels[ui->qs_br_idx] != hb))
        qs_build_brightness(ui, hb);

    u32 ok = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    u32 back = (ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE) | PSP_CTRL_START;
    if (in->pressed & back) {
        ui->qs_open = 0;
        qs_flush_cfw(ui);
        sound_play(SND_SIDE_OUT);
        return;
    }

    int move = step_input(ui, in, dt, 1);
    if (move == -2 || move == 2) {
        int step = move < 0 ? -1 : 1;
        int next = (ui->qs_sel + step + QS_COUNT) % QS_COUNT;
        if (next != ui->qs_sel) {
            ui->qs_sel = next;
            sound_play(SND_MOVE);
        }
        return;
    }

    int nclock = sys_ark_version() == 4 ? CLOCK_333 + 1 : CLOCK_COUNT;
    if (move == -1 || move == 1) {
        switch (ui->qs_sel) {
        case QS_VOLUME:
            if (ui->qs_vol >= 0) {
                int nv = (int)clampf(ui->qs_vol + move, 0, 30);
                if (nv != ui->qs_vol) {
                    int now = sys_set_volume(nv);
                    if (now >= 0 && now <= 30)
                        ui->qs_vol = now;
                }
            }
            break;
        case QS_BRIGHTNESS:
            if (ui->qs_br_n > 0) {
                int ni = (int)clampf(ui->qs_br_idx + move, 0, ui->qs_br_n - 1);
                if (ni != ui->qs_br_idx) {
                    int now = sys_set_brightness(ui->qs_br_levels[ni]);
                    qs_build_brightness(ui, (now >= 0 && now <= 100) ? now : ui->qs_br_levels[ni]);
                    sound_play(move > 0 ? SND_SLIDER_UP : SND_SLIDER_DN);
                }
            }
            break;
        case QS_CPU:
            g_cfw.clock_game = (g_cfw.clock_game + move + nclock) % nclock;
            ui->qs_cfw_dirty = 1;
            ui->qs_save_timer = 0.35f;
            sound_play(move > 0 ? SND_SLIDER_UP : SND_SLIDER_DN);
            break;
        case QS_MUSIC:
            if (in->pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
                if (music_current() >= 0 && music_state() != MUSIC_STOPPED) {
                    if (move < 0)
                        music_prev();
                    else
                        music_next();
                    ui->qs_step_dir = move;
                    ui->qs_step_time = 0.22f;
                    sound_play(SND_MUSIC_ACT);
                } else {
                    sound_play(SND_ERROR);
                }
            }
            break;
        }
        return;
    }

    if (in->pressed & ok) {
        switch (ui->qs_sel) {
        case QS_BRIGHTNESS:
            if (ui->qs_br_n > 0) {
                int ni = (ui->qs_br_idx + 1) % ui->qs_br_n;
                int prev = ui->qs_br_levels[ui->qs_br_idx];
                int want = ui->qs_br_levels[ni];
                int now = sys_set_brightness(want);
                if (want > prev && now >= 0 && now == prev)
                    now = sys_set_brightness(0);
                qs_build_brightness(ui, (now >= 0 && now <= 100) ? now : want);
                sound_play(SND_SLIDER_UP);
            } else {
                sound_play(SND_ERROR);
            }
            break;
        case QS_CPU:
            g_cfw.clock_game = (g_cfw.clock_game + 1) % nclock;
            ui->qs_cfw_dirty = 1;
            ui->qs_save_timer = 0.35f;
            sound_play(SND_SLIDER_UP);
            break;
        case QS_MUSIC:
            if (music_current() >= 0 && music_state() != MUSIC_STOPPED) {
                music_toggle_pause();
                sound_play(SND_MUSIC_ACT);
            } else if (music_count() > 0) {
                int tidx = music_view_track(ui, ui->music_sel);
                music_play(tidx >= 0 ? tidx : 0);
                sound_play(SND_MUSIC_ACT);
            } else {
                sound_play(SND_ERROR);
            }
            break;
        }
    }
}

/* UI_SETTINGS / UI_ACTION (ui->cc_action) / UI_NONE */
static int update_cc(Ui *ui, const UiInput *in, float dt)
{
    float anim_mul = g_reduce_motion ? 3.5f : 1.0f;
    ui->cc_anim = clampf(ui->cc_anim + (ui->cc_open ? 5.5f : -8) * anim_mul * dt, 0, 1);
    ui->cc_pos = approach(ui->cc_pos, ui->cc_sel, 18.0f, dt);
    ui->cc_label = g_reduce_motion ? 1.0f : clampf(ui->cc_label + dt * 7, 0, 1);
    if (ui->cc_leave > 0) {
        /* tona till svart först – sedan byter main.c läge utan att något blinkar */
        ui->cc_leave += dt / CC_LEAVE;
        if (ui->cc_leave < 1)
            return UI_NONE;
        ui->cc_leave = 0;
        ui->cc_open = 0;
        ui->cc_anim = 0;
        return UI_ACTION;
    }
    if (!ui->cc_open)
        return UI_NONE;
    int move = step_input(ui, in, dt, 1);
    if (move) {
        int step = (move == -2 || move == -1) ? -1 : 1;
        int next = (ui->cc_sel + step + CC_COUNT) % CC_COUNT;
        if (next != ui->cc_sel) {
            ui->cc_sel = next;
            ui->cc_confirm = 0;
            ui->cc_label = 0;
            sound_play(SND_MOVE);
        }
    }
    u32 ok = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    u32 back = (ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE) | PSP_CTRL_HOME | PSP_CTRL_SELECT;
    if (in->pressed & back) {
        ui->cc_open = 0;
        sound_play(SND_SIDE_OUT);
        return UI_NONE;
    }
    if (!(in->pressed & ok))
        return UI_NONE;
    /* [medhatk] Slot 3 (CC_STANDBY) maps to 0 here because it transitions to UI_STANDBY rather than SA_* */
    static const int actions[CC_COUNT] = { 0, 0, SA_SUSPEND, 0, SA_USB, SA_FILES, 0, SA_XMB, SA_RESTART, SA_SHUTDOWN };
    switch (ui->cc_sel) {
    case CC_MUSIC:
        if (music_current() >= 0 && music_state() != MUSIC_STOPPED) {
            music_toggle_pause();
            sound_play(SND_MUSIC_ACT);
        } else if (music_count()) {
            int tidx = music_view_track(ui, ui->music_sel);
            music_play(tidx >= 0 ? tidx : 0);
            sound_play(SND_MUSIC_ACT);
        } else {
            sound_play(SND_ERROR);
        }
        return UI_NONE;
    case CC_SCREENSHOT:
        ui->cc_open = 0;
        ui->cc_anim = 0;
        osd_request_screenshot();
        return UI_NONE;
    case CC_STANDBY:
        /* [medhatk] Close Control Center and hand off to main.c standby_mode() loop */
        ui->cc_open = 0;
        ui->cc_anim = 0;
        sound_play(SND_SIDE_OUT);
        return UI_STANDBY;
    case CC_SETTINGS:
        ui->cc_open = 0;
        return UI_SETTINGS;
    case CC_RESTART:
    case CC_OFF:
        if (!ui->cc_confirm) { /* som i inställningarna: ✕ två gånger */
            ui->cc_confirm = 1;
            ui->cc_label = 0;
            sound_play(SND_MSG_TOAST);
            return UI_NONE;
        }
        break;
    }
    ui->cc_confirm = 0;
    ui->cc_action = actions[ui->cc_sel];
    ui->cc_leave = 0.001f;
    sound_play(SND_SELECT);
    return UI_NONE;
}

static void launch_selected_game(Ui *ui, int from_popup)
{
    int idx = ui_selected(ui);
    if (idx < 0)
        return;
    ui->launch_from_popup = from_popup;
    ui->launch = 0;
    if (s_meta) {
        meta(idx)->played = ++s_played_max;
        meta_save(ui->list, META_PLAYED);
    }
    sound_play(SND_LAUNCH);
}

static void request_launch(Ui *ui)
{
    if (!ui->can_launch) {
        ui_toast(ui, L(S_NO_ARK));
        sound_play(SND_ERROR);
        return;
    }
    if (g_launch_confirm) {
        ui->launch_confirm = 1;
        ui->launch_confirm_anim = 0;
        ui->still = BG_DELAY; /* load this game's cover immediately for the LiveArea card */
        sound_play(SND_OPEN);
    } else {
        launch_selected_game(ui, 0);
    }
}

int ui_update(Ui *ui, const UiInput *in, float dt)
{
    ui->time += dt;
    ui->video_player_input = *in;
    ui->video_player_dt = dt;
    ui->video_player_input_pending = 1;
    float anim_mul = g_reduce_motion ? 3.5f : 1.0f;
    ui->intro = clampf(ui->intro + dt * 2.2f * anim_mul, 0, 1);
    ui->tab_anim = clampf(ui->tab_anim + dt * 4.0f * anim_mul, 0, 1);
    if (ui->toast_time > 0)
        ui->toast_time -= dt;
    if (ui->video_player)
        return UI_NONE; /* playback controls are consumed inside the active GU frame */
    if (ui->del_open) {
        ui->del_anim = clampf(ui->del_anim + dt * 7.5f * anim_mul, 0.0f, 1.0f);
        preview_want(NULL, -1);
        int move = step_input(ui, in, dt, 1);
        if (move == -1 && ui->del_sel != 0) {
            ui->del_sel = 0;
            sound_play(SND_MOVE);
        } else if (move == 1 && ui->del_sel != 1) {
            ui->del_sel = 1;
            sound_play(SND_MOVE);
        } else if ((move == -2 || move == 2) && ui->repeat_held == 0) {
            ui->del_sel = !ui->del_sel;
            sound_play(SND_MOVE);
        }
        u32 ok = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
        u32 cancel = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
        if (in->pressed & cancel) {
            ui->del_open = 0;
            ui->del_idx = -1;
            sound_play(SND_CLOSE);
        } else if (in->pressed & ok) {
            ui->del_open = 0;
            if (ui->del_sel == 0)
                return UI_DELETE;
            ui->del_idx = -1;
            sound_play(SND_CLOSE);
        }
        return UI_NONE; /* modal owns all controls while open */
    }
    if (ui->launch_confirm) {
        ui->launch_confirm_anim = clampf(ui->launch_confirm_anim + dt * 7.5f * anim_mul, 0.0f, 1.0f);
        /* Keep the async background queue moving while the modal owns the controls. */
        ui->still += dt;
        update_background(ui, dt);
        u32 confirm = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
        u32 cancel = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
        if (in->pressed & cancel) {
            ui->launch_confirm = 0;
            if (ui->tab == TAB_SEARCH)
                ui->search_launch_idx = -1;
            sound_play(SND_BACK);
        } else if (in->pressed & (confirm | PSP_CTRL_START)) {
            ui->launch_confirm = 0;
            launch_selected_game(ui, 1);
        }
        return UI_NONE; /* the confirmation dialog consumes every other control */
    }
    if (ui->umd_video_confirm) {
        int move = step_input(ui, in, dt, 1);
        if (move) {
            ui->umd_video_confirm_sel = (ui->umd_video_confirm_sel + (move > 0 ? 1 : -1) + 2) % 2;
            sound_play(SND_MOVE);
        }
        u32 confirm = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
        u32 cancel = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
        if (in->pressed & cancel) {
            ui->umd_video_confirm = 0;
            sound_play(SND_BACK);
        } else if (in->pressed & (confirm | PSP_CTRL_START)) {
            ui->umd_video_confirm = 0;
            if (ui->umd_video_confirm_sel == 0) {
                ui->cc_action = SA_UMD_VIDEO;
                ui->cc_leave = 0.001f; /* keep the existing fade and mount action path */
                sound_play(SND_SELECT);
            } else {
                sound_play(SND_BACK);
            }
        }
        return UI_NONE; /* keep all other Media controls behind the modal */
    }
    media_poll(ui);

    if (ui->launch >= 0) {
        preview_want(NULL, -1); /* spelets musik ska inte spela över startljudet */
        if (ui->launch_from_popup) {
            ui->still += dt;
            update_background(ui, dt);
        }
        if (ui->tab == TAB_GAMES || ui->tab == TAB_APPS)
            ui->pos = approach(ui->pos, ui->sel[ui->tab], 12.0f, dt);
        ui->launch += dt / (g_reduce_motion ? LAUNCH_LEN * 0.4f : LAUNCH_LEN);
        return ui->launch >= 1 ? UI_LAUNCH : UI_NONE;
    }
    /* alternativmenyn: ✕ väljer, ○ eller □ stänger – resten av gränssnittet får inga knappar */
    ui->menu_anim = clampf(ui->menu_anim + (ui->menu_open ? 7 : -7) * anim_mul * dt, 0, 1);
    static const UiInput none = { 0, 0, 128, 128 };
    /* HOME öppnar Control Center var man än är (utom under startanimationen) och stänger
     * andra paneler – före dem, så att ingen av dem sväljer knappen */
    if ((in->pressed & PSP_CTRL_HOME) && !ui->cc_open && ui->intro >= 1) {
        ui_open_cc(ui);
        in = &none;
    }
    if (g_btn_start == 0 && (in->pressed & PSP_CTRL_START) && !ui->qs_open && ui->intro >= 1) {
        ui_open_qs(ui);
        in = &none;
    }
    if (ui->menu_open) {
        u32 ok = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
        u32 back = (ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE) | PSP_CTRL_SQUARE | PSP_CTRL_TRIANGLE;
        int move = step_input(ui, in, dt, 1);
        int items = menu_count(ui);
        ui->menu_rows = items;
        if ((move == 2 || move == -2) && items > 1) {
            ui->menu_sel = (ui->menu_sel + move / 2 + items) % items;
            sound_play(SND_MOVE);
        }
        if (in->pressed & ok) {
            menu_choose(ui);
            if (ui->want_info) {
                ui->want_info = 0;
                return UI_INFO;
            }
            if (ui->want_savedata) {
                ui->want_savedata = 0;
                return UI_SAVEDATA;
            }
        } else if (in->pressed & back) {
            ui->menu_open = 0;
            sound_play(SND_CLOSE);
        }
        in = &none;
    }
    /* Flytta: ← → flyttar kortet, ✕ / ○ / □ klart */
    if (ui->moving) {
        int move = step_input(ui, in, dt, 0);
        if (move)
            arrange_step(ui, move);
        if (in->pressed & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE | PSP_CTRL_SQUARE)) {
            stop_arrange(ui);
            sound_play(SND_SELECT);
        }
        in = &none;
    }
    int cc_was_open = ui->cc_open || ui->cc_leave > 0; /* på väg ut (t.ex. UMD Video): inga knappar */
    int cc = update_cc(ui, in, dt);
    if (cc != UI_NONE)
        return cc;
    if (cc_was_open)
        in = &none;
    int qs_was_open = ui->qs_open;
    update_qs(ui, in, dt);
    if (qs_was_open)
        in = &none;
    int cat_was_open = ui->cat_open;
    update_categories(ui, in, dt);
    if (cat_was_open)
        in = &none;
    if ((in->pressed & PSP_CTRL_SELECT) && ui->intro >= 1) {
        if (g_btn_select == 0 &&
            (ui->tab == TAB_GAMES || ui->tab == TAB_APPS || ui->tab == TAB_LIBRARY)) {
            open_categories(ui);
            in = &none;
        } else if (g_btn_select == 1 && tab_visible(TAB_MUSIC) &&
                   ((ui->tab == TAB_GAMES || ui->tab == TAB_APPS || ui->tab == TAB_LIBRARY || ui->tab == TAB_MEDIA) ||
                    (ui->tab == TAB_PICTURES && !ui->pic_viewing) ||
                    (ui->tab == TAB_VIDEO && !ui->vid_viewing))) {
            switch_tab(ui, TAB_MUSIC);
            in = &none;
        }
    }
    if (ui->tab == TAB_PICTURES && (ui->pic_viewing || ui->pic_folder >= 0) && in != &none) {
        update_pictures(ui, in, dt);
        in = &none;
    }
    if (ui->tab == TAB_VIDEO && ui->vid_viewing && in != &none) {
        update_videos(ui, in, dt);
        in = &none;
    }

    /* L och R bläddrar direkt genom toppradens synliga val:
     * Games (0) <-> Apps (1) <-> Library (2) <-> Media (3) */
    if ((in->pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && in != &none && ui->intro >= 1) {
        int sec = top_nav_group(ui->tab);
        if (sec < 0)
            sec = 0;
        int step = (in->pressed & PSP_CTRL_RTRIGGER) ? 1 : -1;
        static const int sec_tabs[4] = { TAB_GAMES, TAB_APPS, TAB_LIBRARY, TAB_MEDIA };
        for (int tries = 1; tries <= 3; tries++) {
            int next_sec = (sec + step * tries + 16) % 4;
            if (top_group_visible(next_sec)) {
                switch_tab(ui, sec_tabs[next_sec]);
                break;
            }
        }
    }

    int overlay = in == &none; /* en panel är öppen: knapprepetitionen tillhör den */
    int tab_before = ui->tab;
    if (ui->tab == TAB_MUSIC && !overlay)
        update_music(ui, in, dt);
    if (ui->tab == TAB_PICTURES && !overlay)
        update_pictures(ui, in, dt);
    if (ui->tab == TAB_VIDEO && !overlay)
        update_videos(ui, in, dt);
    if (ui->tab == TAB_SEARCH && !overlay)
        update_search(ui, in, dt);
    if (ui->tab != tab_before) /* t.ex. ○ i sökningen: samma tryck ska inte gälla i fliken man kom till */
        in = &none;

    u32 confirm = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    u32 back_btn = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;

    /* Media-raden: synliga kort bland Music, Pictures och Videos */
    if (ui->tab == TAB_MEDIA && !overlay) {
        int kinds[3];
        int nm = media_visible_kinds(kinds);
        if (ui->sel[TAB_MEDIA] >= nm)
            ui->sel[TAB_MEDIA] = nm - 1;
        int move_m = nm > 1 ? step_input(ui, in, dt, 0) : 0;
        if (move_m) {
            int next = (ui->sel[TAB_MEDIA] + move_m + nm) % nm;
            if (next != ui->sel[TAB_MEDIA]) {
                int wrapped = abs(next - ui->sel[TAB_MEDIA]) > 1;
                ui->sel[TAB_MEDIA] = next;
                if (wrapped)
                    ui->pos = next + (move_m > 0 ? -0.7f : 0.7f);
                ui->still = 0;
                sound_play(wrapped ? SND_BUMPER : SND_TILE);
            }
        }
        if ((in->pressed & confirm) && ui->intro >= 1) {
            static const int media_tabs[3] = { TAB_MUSIC, TAB_PICTURES, TAB_VIDEO };
            switch_tab(ui, media_tabs[kinds[ui->sel[TAB_MEDIA]]]);
        }
    }

    int count = ui->tab < TAB_MUSIC ? view(ui)->count : 0;
    int is_row_tab = ui->tab == TAB_GAMES || ui->tab == TAB_APPS;
    int has_lib_card = row_has_library_card(ui->tab, count);
    int row_count = has_lib_card ? count + 1 : count; /* +1 för Spelbibliotekskortet längst till höger */
    int *sel = &ui->sel[ui->tab];
    if (is_row_tab && row_count > 0 && *sel >= row_count)
        *sel = row_count - 1;
    int grid = ui->tab == TAB_LIBRARY;
    if (grid && !overlay && (in->pressed & back_btn) && ui->intro >= 1) {
        switch_tab(ui, TAB_GAMES);
        sound_play(SND_BACK);
    }
    /* △-genväg på huvudflikarna (anpassningsbar: Sök / Inställningar / Av) – musikfliken har △ för album */
    if ((is_row_tab || ui->tab == TAB_MEDIA || grid) && (in->pressed & PSP_CTRL_TRIANGLE) &&
        ui->intro >= 1 && ui->launch < 0) {
        if (g_btn_triangle == 0) {
            switch_tab(ui, TAB_SEARCH);
            in = &none;
        } else if (g_btn_triangle == 1) {
            return UI_SETTINGS;
        }
    }
    if ((is_row_tab || grid) && (in->pressed & PSP_CTRL_SQUARE) && ui_selected(ui) >= 0 &&
        ui->intro >= 1 && ui->launch < 0) {
        ui->menu_open = 1;
        ui->menu_sel = 0;
        ui->menu_rows = menu_count(ui);
        sound_play(SND_OPEN);
    }
    int move = ui->tab >= TAB_MUSIC || overlay ? 0 : step_input(ui, in, dt, grid);
    if (move && row_count) {
        int next = *sel;
        if (move == 2 || move == -2) {
            int rows = (row_count + GRID_COLS - 1) / GRID_COLS;
            int r = *sel / GRID_COLS, c = *sel % GRID_COLS;
            r = step_wrap(ui, r, move > 0 ? 1 : -1, rows);
            next = r * GRID_COLS + c;
            if (next >= row_count)
                next = row_count - 1;
        } else {
            next = step_wrap(ui, *sel, move, row_count);
        }
        if (next != *sel) {
            int wrapped = !grid && abs(next - *sel) > 1;
            *sel = next;
            if (wrapped)
                ui->pos = next + (move > 0 ? -0.7f : 0.7f);
            ui->still = 0;
            sound_play(wrapped ? SND_BUMPER : (grid ? SND_MOVE : SND_TILE));
        }
    }
    ui->still += dt;

    /* START (om valt) eller ✕ startar valt spel – eller öppnar Spelbiblioteket om sista kortet är valt */
    u32 launch_btn = confirm | (g_btn_start == 1 ? PSP_CTRL_START : 0);
    if (ui->tab < TAB_MUSIC && (in->pressed & launch_btn) && row_count && ui->intro >= 1) {
        if (has_lib_card && *sel == count) {
            switch_tab(ui, TAB_LIBRARY);
        } else if (ui_selected(ui) >= 0) {
            request_launch(ui);
        }
    }

    /* rutnätet rullar så att markerad rad alltid syns helt */
    int row = count ? *sel / GRID_COLS : 0;
    if (grid) {
        if (row < ui->grid_target)
            ui->grid_target = row;
        if (row > ui->grid_target + GRID_ROWS - 1)
            ui->grid_target = row - (GRID_ROWS - 1);
        ui->grid_scroll = approach(ui->grid_scroll, ui->grid_target, 14.0f, dt);
    }

    ui->pos = approach(ui->pos, *sel, is_row_tab ? 11.5f : 13.0f, dt);
    if (fabsf(ui->pos - *sel) < 0.001f)
        ui->pos = *sel;
    if (ui->tab < TAB_MUSIC && *sel < count)
        loader_focus(*sel);
    if (music_needs_cjk())
        font_ensure_cjk(); /* japanska/ryska låttitlar (laddas bara en gång) */
    update_background(ui, dt);
    update_cover(ui, dt);

    /* spelets video och musik, som i XMB – eller vald video i Videospelaren (TAB_VIDEO) */
    int pv = -1;
    int pv_card = 0;
    const Entry *pv_entry = NULL;
    if (!ui->video_player && ui->tab == TAB_VIDEO && s_nvids > 0 && ui->vid_still >= 0.14f && !ui->cc_open && !ui->qs_open) {
        pv = VID_PREVIEW + ui->vid_sel;
        pv_entry = &s_vids[ui->vid_sel].entry;
    } else if (g_previews && is_row_tab && !overlay && ui->cat_anim <= 0 &&
               ui->cc_anim <= 0 && ui->qs_anim <= 0 && ui->intro >= 1 && ui->still >= PREVIEW_DELAY) {
        pv = ui_selected(ui);
        if (pv >= 0) {
            pv_entry = &ui->list->items[pv];
            pv_card = 1;
        }
    }
    preview_want_ex(pv_entry, pv, pv_card);
    if (pv >= 0 && preview_frame(pv))
        ui->preview_anim = clampf(ui->preview_anim + dt * 4, 0, 1);
    else
        ui->preview_anim = 0;

    IconSlot *slot = loader_icon(ui_selected(ui));
    float target[3] = { 120, 120, 120 };
    if (slot && slot->state == SLOT_READY)
        accent_target(slot->accent, target);
    for (int k = 0; k < 3; k++)
        ui->accent[k] = approach(ui->accent[k], target[k], 5.0f, dt);

    if (ui->label_for != label_key(ui)) {
        fit_label(ui);
        ui->label_anim = g_reduce_motion ? 1.0f : 0.0f;
    }
    ui->label_anim = g_reduce_motion ? 1.0f : clampf(ui->label_anim + dt * 5.0f, 0, 1);
    return UI_NONE;
}

/* --- ritning --- */

/* Temats yta med ett mjukt ljus uppifrån – syns när spelet saknar bild (eller bilderna är avstängda). */
static u32 mix_rgba(u32 a, u32 b, float t)
{
    t = clampf(t, 0.0f, 1.0f);
    u32 out = 0;
    for (int s = 0; s < 32; s += 8)
        out |= (u32)(lerpf((a >> s) & 0xFF, (b >> s) & 0xFF, t) + 0.5f) << s;
    return out;
}

static float ui_art_alpha(const Ui *ui)
{
    if (g_wallpaper[0])
        return 1.0f;
    if (!ui)
        return 0.0f;
    if (ui->bg_cur)
        return ui->bg_old ? 1.0f : clampf(ui->bg_fade, 0.0f, 1.0f);
    if (ui->bg_old)
        return clampf(1.0f - ui->bg_fade, 0.0f, 1.0f);
    return 0.0f;
}

/* För ljusa teman: ger `light_ink` över temabakgrunden och tonar mot `over_art`
 * när en spelbild eller egen bakgrundsbild ligger bakom. */
static u32 ink_over_art(const Theme *t, u32 light_ink, u32 over_art, float art_a)
{
    if (!t || !t->ink)
        return over_art;
    return art_a > 0.001f ? mix_rgba(light_ink, over_art, art_a) : light_ink;
}

static void draw_spotlight(const float tone[3], float time)
{
    if (strcmp(s_wall_for, g_wallpaper)) { /* bytt i inställningarna – laddas sällan, från cachen */
        tex_free(s_wall);
        s_wall = art_load_wallpaper(g_wallpaper);
        snprintf(s_wall_for, sizeof(s_wall_for), "%s", g_wallpaper);
    }
    if (s_wall)
        gfx_tex(s_wall, 0, 0, SCREEN_W, SCREEN_H, RGBA(190, 190, 195, 255)); /* lite mörkare för texten */
    else
        theme_backdrop(theme_cur(), time, tone, 0, 1);
}

static void rot_pt(float cx, float cy, float cs, float sn, float lx, float ly, float *ox, float *oy)
{
    *ox = cx + lx * cs - ly * sn;
    *oy = cy + lx * sn + ly * cs;
}

/* Tilted 2x2 PlayStation geometric symbols in the lower-right backdrop matching Figma. */
static void draw_ps_watermark(u32 color)
{
    static int inited;
    static float sq_xy[26], tri_xy[18], x1_xy[4], x2_xy[4], ring_xy[58];
    if (!inited) {
        const float ang = -0.244f; /* -14 deg */
        const float cs = cosf(ang), sn = sinf(ang);
        const float bx = 422.0f, by = 170.0f, off = 23.5f;
        float cx, cy;

        rot_pt(bx, by, cs, sn, -off, -off, &cx, &cy);
        static const float sq[26] = {
              0.0f, -13.5f,  10.0f, -13.5f,  12.6f, -12.6f,  13.5f, -10.0f,
             13.5f,  10.0f,  12.6f,  12.6f,  10.0f,  13.5f, -10.0f,  13.5f,
            -12.6f,  12.6f, -13.5f,  10.0f, -13.5f, -10.0f, -12.6f, -12.6f,
              0.0f, -13.5f
        };
        for (int i = 0; i < 13; i++)
            rot_pt(cx, cy, cs, sn, sq[i * 2], sq[i * 2 + 1], &sq_xy[i * 2], &sq_xy[i * 2 + 1]);

        rot_pt(bx, by, cs, sn, off, -off, &cx, &cy);
        static const float tri[18] = {
              0.0f,  12.0f, -12.5f,  12.0f, -14.2f,  10.4f, -13.5f,   8.0f,
             -1.3f, -13.2f,   1.3f, -13.2f,  13.5f,   8.0f,  14.2f,  10.4f,
              0.0f,  12.0f
        };
        for (int i = 0; i < 9; i++)
            rot_pt(cx, cy, cs, sn, tri[i * 2], tri[i * 2 + 1], &tri_xy[i * 2], &tri_xy[i * 2 + 1]);

        rot_pt(bx, by, cs, sn, -off, off, &cx, &cy);
        static const float x1[4] = { -11.5f, -11.5f,  11.5f, 11.5f };
        static const float x2[4] = {  11.5f, -11.5f, -11.5f, 11.5f };
        for (int i = 0; i < 2; i++) {
            rot_pt(cx, cy, cs, sn, x1[i * 2], x1[i * 2 + 1], &x1_xy[i * 2], &x1_xy[i * 2 + 1]);
            rot_pt(cx, cy, cs, sn, x2[i * 2], x2[i * 2 + 1], &x2_xy[i * 2], &x2_xy[i * 2 + 1]);
        }

        rot_pt(bx, by, cs, sn, off, off, &cx, &cy);
        for (int i = 0; i < 29; i++) {
            float a = (float)i * (6.2831853f / 28.0f);
            ring_xy[i * 2] = cx + cosf(a) * 14.5f;
            ring_xy[i * 2 + 1] = cy + sinf(a) * 14.5f;
        }
        inited = 1;
    }

    const float sw = 3.2f;
    u32 cols[29];
    for (int i = 0; i < 29; i++)
        cols[i] = color;
    gfx_stroke(sq_xy, cols, 13, sw);
    gfx_stroke(tri_xy, cols, 9, sw);
    gfx_stroke(x1_xy, cols, 2, sw);
    gfx_stroke(x2_xy, cols, 2, sw);
    gfx_stroke(ring_xy, cols, 29, sw);
}

void ui_draw_calm_backdrop(const Theme *t, float time, const float accent[3], int allow_wallpaper)
{
    const Theme *cur = t ? t : theme_cur();
    int is_default = (cur == theme_get(0));

    if (allow_wallpaper && g_wallpaper[0]) {
        draw_spotlight(accent, time);
        gfx_gradient_v(0, 0, SCREEN_W, 120, RGBA(0, 0, 0, 145), RGBA(0, 0, 0, 0));
        gfx_gradient_v(0, 160, SCREEN_W, SCREEN_H - 160, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 155));
    } else if (is_default) {
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(9, 13, 19, 255));
    } else {
        theme_backdrop(cur, time, accent, 0, 1);
        if (cur->deco == DECO_ANNIV || cur->deco == DECO_ANNIV_DARK)
            return; /* inbyggd 30th Anniversary-bakgrund innehåller redan symboler och märke */
        if (!cur->ink)
            gfx_gradient_v(0, 175, SCREEN_W, SCREEN_H - 175, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 95));
    }

    /* Figma ambient flowing waves (broad swells + crisp glowing wave ridges). */
    if (g_backdrop_fx & 1) {
        float xy[48];
        u32 colors[24];
        for (int row = 0; row < 2; row++) {
            for (int p = 0; p < 24; p++) {
                float px = p * (SCREEN_W / 23.0f);
                float tt = px / SCREEN_W;
                float swell = sinf(tt * 4.2f + time * 0.14f + row * 0.9f) * 14.0f;
                float py = 204.0f + row * 15.0f + tt * 18.0f + swell;
                xy[p * 2] = px;
                xy[p * 2 + 1] = py;
                colors[p] = is_default ? RGBA(18, 52, 98, 52 - row * 10)
                          : cur->ink   ? COLOR_ALPHA(cur->ink->panel_deep, 42 - row * 10)
                                       : COLOR_ALPHA(cur->accent, 36 - row * 8);
            }
            gfx_stroke(xy, colors, 24, 18.0f - row * 4.0f);
        }
        for (int line = 0; line < 2; line++) {
            for (int p = 0; p < 24; p++) {
                float px = p * (SCREEN_W / 23.0f);
                float tt = px / SCREEN_W;
                float py = 212.0f + line * 11.0f + sinf(tt * 4.6f + time * 0.18f + line * 1.4f) * (12.0f - line * 2.0f)
                         + tt * 14.0f;
                xy[p * 2] = px;
                xy[p * 2 + 1] = py;
                colors[p] = is_default ? RGBA(56, 128, 214, 52 - line * 14)
                          : cur->ink   ? COLOR_ALPHA(cur->ink->border_hi, 52 - line * 14)
                                       : COLOR_ALPHA(cur->accent, 48 - line * 12);
            }
            gfx_stroke(xy, colors, 24, 2.0f - line * 0.5f);
        }
    }

    if (g_backdrop_fx & 2) {
        u32 watermark = is_default ? RGBA(126, 158, 200, 19)
                      : cur->ink   ? COLOR_ALPHA(cur->ink->shadow, 26)
                                   : COLOR_ALPHA(cur->accent, 22);
        draw_ps_watermark(watermark);
    }
}

static void draw_background(Ui *ui)
{
    int has_art = ui->bg_cur != NULL || ui->bg_old != NULL;

    /* Visa lugn temabakgrund som grund på flikarna, men låt spelets bakgrundsbild (PIC1)
     * tonas in ovanpå när "Spelens bilder i bakgrunden" (g_theme_art) är aktiverat. */
    if (!ui->bg_cur || (ui->bg_fade < 1 && !ui->bg_old))
        ui_draw_calm_backdrop(theme_cur(), g_reduce_motion ? 0.0f : ui->time, ui->accent, 1);

    if (has_art) {
        const u32 tint = RGBA(205, 205, 210, 0);
        int fade = (int)(ui->bg_fade * 255);
        if (ui->bg_old)
            gfx_tex(ui->bg_old, 0, 0, SCREEN_W, SCREEN_H, tint | (u32)(ui->bg_cur ? 255 : 255 - fade) << 24);
        if (ui->bg_cur)
            gfx_tex(ui->bg_cur, 0, 0, SCREEN_W, SCREEN_H, tint | (u32)fade << 24);

        /* toningar: uppe (flikar/kort), vänster (text) och nere (fotlist/knappar) */
        gfx_gradient_v(0, 0, SCREEN_W, 120, RGBA(0, 0, 0, 165), RGBA(0, 0, 0, 0));
        gfx_gradient_h(0, 0, 300, SCREEN_H, RGBA(0, 0, 0, 120), RGBA(0, 0, 0, 0));
        gfx_gradient_v(0, 160, SCREEN_W, SCREEN_H - 160, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 175));
    }
}

/* Laddas batteriet sveper fyllningen från nivån upp till fullt om och om igen,
 * och en liten blixt syns till vänster om batteriet. */
/* bolt_gap: extra plats mellan blixten och batteriet (för procent/tid kvar) */
static void draw_battery(float x, float y, int percent, int charging, float time, float a, float bolt_gap,
                         const Theme *t, float art_a)
{
    u32 fg = ink_over_art(t, t->ink ? t->ink->fg_hi : LIGHT, LIGHT, art_a);
    u32 inside = ink_over_art(t, t->top, DARK, art_a);
    u32 low = ink_over_art(t, t->ink ? t->ink->err : RGBA(255, 95, 85, 255), RGBA(255, 95, 85, 255), art_a);
    gfx_round_rect(x, y, 20, 10, 2.5f, with_alpha(fg, 0.85f * a));
    gfx_round_rect(x + 1.3f, y + 1.3f, 17.4f, 7.4f, 1.8f, with_alpha(inside, a));
    gfx_rect(x + 20, y + 3, 1.8f, 4, with_alpha(fg, 0.85f * a));
    if (percent >= 0) {
        const float full = 14.8f;
        float w = full * percent / 100.0f;
        if (charging) {
            float p = fmodf(time, 1.8f) / 1.8f;
            float sweep = w + (full - w) * smooth(p / 0.8f);
            float fade = 1 - smooth((p - 0.75f) / 0.25f);
            gfx_round_rect(x + 2.6f, y + 2.6f, sweep + 0.4f, 4.8f, 1, with_alpha(fg, 0.5f * fade * a));
        }
        u32 c = percent <= 15 && !charging ? low : fg;
        gfx_round_rect(x + 2.6f, y + 2.6f, w + 0.4f, 4.8f, 1, with_alpha(c, a));
    }
    if (charging) {
        /* 1,4× större än förut: i den gamla storleken blev blixten bara några taggiga pixlar */
        const float s = 1.4f;
        float cx = x - 7 - bolt_gap, cy = y + 5;
        float bolt[12] = { cx + 1.6f * s, cy - 5.2f * s, cx - 2.6f * s, cy + 0.9f * s, cx - 0.2f * s, cy + 0.9f * s,
                           cx - 1.6f * s, cy + 5.2f * s, cx + 2.6f * s, cy - 0.9f * s, cx + 0.2f * s, cy - 0.9f * s };
        gfx_fan(cx, cy, bolt, 6, with_alpha(fg, 0.9f * a));
    }
}

/* Egenritad not (två noter med balk), centrerad i (cx, cy), höjd ≈ size */
static void draw_note(float cx, float cy, float size, u32 color)
{
    float r = size * 0.2f, sw = fmaxf(size * 0.09f, 1.2f);
    float lx = cx - size * 0.28f, rx = cx + size * 0.32f;
    float ly = cy + size * 0.32f, ry = cy + size * 0.24f;
    float top_l = cy - size * 0.42f, top_r = cy - size * 0.5f;
    gfx_circle(lx, ly, r, color);
    gfx_circle(rx, ry, r, color);
    gfx_rect(lx + r - sw, top_l, sw, ly - top_l, color);
    gfx_rect(rx + r - sw, top_r, sw, ry - top_r, color);
    float beam = size * 0.17f;
    float xy[8] = { lx + r - sw, top_l, rx + r, top_r, lx + r - sw, top_l + beam, rx + r, top_r + beam };
    u32 c[4] = { color, color, color, color };
    gfx_quad(xy, c);
}

static void format_time(char *out, int size, float sec)
{
    int t = sec > 0 ? (int)sec : 0;
    snprintf(out, size, "%d:%02d", t / 60, t % 60);
}

/* blandar två färger (RGB), t = 0 → a, 1 → b, helt ogenomskinlig */
static u32 mix(u32 a, u32 b, float t)
{
    u32 out = 0xFF000000;
    for (int s = 0; s < 24; s += 8)
        out |= (u32)lerpf((a >> s) & 0xFF, (b >> s) & 0xFF, clampf(t, 0, 1)) << s;
    return out;
}

/* Sök- och inställningsikoner uppe till höger i toppraden (som på PS5): förrenderade och
 * kantutjämnade i 16 × 16 (tools/make_icons.ps1 → icons.h), ritade pixel för pixel */
static void draw_icon_wh(const unsigned char *alpha, int w, int h, Texture **tex, float x, float y, u32 c)
{
    if (!*tex && (*tex = tex_create(w, h, GU_PSM_8888))) {
        u32 *px = (*tex)->data;
        for (int row = 0; row < h; row++)
            for (int col = 0; col < w; col++)
                px[row * (*tex)->stride + col] = RGBA(255, 255, 255, alpha[row * w + col]);
        tex_flush(*tex);
    }
    if (*tex)
        gfx_tex_1to1(*tex, x, y, c);
}

static void draw_icon_n(const unsigned char *alpha, int n, Texture **tex, float cx, float cy, u32 c)
{
    draw_icon_wh(alpha, n, n, tex, cx - n / 2.0f, cy - n / 2.0f, c);
}

static void draw_icon(const unsigned char *alpha, Texture **tex, float cx, float cy, u32 c)
{
    draw_icon_n(alpha, ICON_N, tex, cx, cy, c);
}

static Texture *mask_tex_get(int id)
{
    static const unsigned char *const masks[UI_ICON_COUNT] = {
        ICON_CAT_PSP5, ICON_CAT_THEME, ICON_CAT_CUSTOMIZE, ICON_CAT_PERF, ICON_CAT_SYSTEM, ICON_CAT_PLUGINS,
        ICON_CAT_POWER, ICON_CAT_ABOUT_PS, ICON_CC_USB, ICON_CC_GEAR,
        ICON_MEDIA_IMAGE, ICON_MEDIA_MUSIC, ICON_MEDIA_VIDEO, ICON_LIBRARY_GAME
    };
    if (id < 0 || id >= UI_ICON_COUNT)
        return NULL;
    int n = id >= UI_ICON_MEDIA_IMAGE ? ICON_MEDIA_N : id >= UI_ICON_CC_USB ? ICON_CC_N : ICON_N;
    if (!s_mask_tex[id] && (s_mask_tex[id] = tex_create(n, n, GU_PSM_8888))) {
        u32 *px = s_mask_tex[id]->data;
        for (int row = 0; row < n; row++)
            for (int col = 0; col < n; col++)
                px[row * s_mask_tex[id]->stride + col] = RGBA(255, 255, 255, masks[id][row * n + col]);
        tex_flush(s_mask_tex[id]);
    }
    return s_mask_tex[id];
}

/* Förrenderade ikoner som även inställningarna använder (kategorier, Control Center). */
void ui_draw_mask_icon(int id, float cx, float cy, u32 c)
{
    Texture *tex = mask_tex_get(id);
    if (!tex)
        return;
    int n = id >= UI_ICON_MEDIA_IMAGE ? ICON_MEDIA_N : id >= UI_ICON_CC_USB ? ICON_CC_N : ICON_N;
    gfx_tex_1to1(tex, cx - n / 2.0f, cy - n / 2.0f, c);
}

static void draw_large_mask_icon(int id, float cx, float cy, float size, u32 c)
{
    static const unsigned char *const masks[4] = {
        ICON_MEDIA_IMAGE, ICON_MEDIA_MUSIC, ICON_MEDIA_VIDEO, ICON_LIBRARY_GAME
    };
    int slot = id - UI_ICON_MEDIA_IMAGE;
    if (slot < 0 || slot >= 4)
        return;
    Texture **tex = &s_mask_tex[id];
    if (!*tex && (*tex = tex_create(ICON_MEDIA_N, ICON_MEDIA_N, GU_PSM_8888))) {
        u32 *px = (*tex)->data;
        for (int row = 0; row < ICON_MEDIA_N; row++)
            for (int col = 0; col < ICON_MEDIA_N; col++)
                px[row * (*tex)->stride + col] = RGBA(255, 255, 255, masks[slot][row * ICON_MEDIA_N + col]);
        tex_flush(*tex);
    }
    if (*tex)
        gfx_tex(*tex, cx - size * 0.5f, cy - size * 0.5f, size, size, c);
}

static void draw_search_icon(float cx, float cy, u32 c)
{
    draw_icon(ICON_SEARCH, &s_search_tex, cx, cy, c);
}

/* Skarpa, kantutjämnade 16x16-ikoner från src/icons.h (genererade via tools/make_icons.ps1). */
static void draw_tab_icon(int idx, float cx, float cy, u32 c)
{
    static const unsigned char *const icons[4] = {
        ICON_TAB_GAMES, ICON_TAB_APPS, ICON_TAB_LIBRARY, ICON_TAB_MUSIC
    };
    if (idx >= 0 && idx < 4)
        draw_icon(icons[idx], &s_tab_tex[idx], cx, cy, c);
}

static void ui_draw_top_bar_transition(int active_tab, int previous_tab, float progress, int in_settings,
                                       float a, float anim_time, const Theme *t, float art_a)
{
    if (!t)
        t = theme_cur();
    u32 pill_col = (t == theme_get(0)) ? RGBA(37, 84, 150, (int)(255 * a))
                                       : COLOR_ALPHA(theme_toggle_on(t), (int)(240 * a));
    u32 main_fg = ink_over_art(t, t->ink ? t->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 dim_fg = ink_over_art(t, t->ink ? t->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);

    static char clock[16];
    static u32 clock_last_us;
    static float cw;
    static int clock_init;
    u32 now_us = sceKernelGetSystemTimeLow();
    if (!clock_init || (u32)(now_us - clock_last_us) >= 250000u) {
        dt_clock_text(clock, sizeof(clock));
        cw = text_width(0.74f, 0, clock);
        clock_last_us = now_us;
        clock_init = 1;
    }
    float right_edge = SCREEN_W - 14.0f;
    text_draw(right_edge, 24.5f, 0.74f, 0, with_alpha(main_fg, a), ALIGN_RIGHT, clock);
    float bx = right_edge - cw - 30;
    static int s_bat_init, s_bat_exist, s_bat_chg, s_bat_lvl, s_bat_mins;
    static u32 bat_last_us;
    if (!s_bat_init || (u32)(now_us - bat_last_us) >= 1000000u) {
        s_bat_exist = scePowerIsBatteryExist();
        s_bat_chg = s_bat_exist && scePowerIsBatteryCharging() > 0;
        s_bat_lvl = s_bat_exist ? scePowerGetBatteryLifePercent() : -1;
        s_bat_mins = (g_battery == 2 && !s_bat_chg) ? scePowerGetBatteryLifeTime() : -1;
        bat_last_us = now_us;
        s_bat_init = 1;
    }
    int charging = testrun_charging() >= 0 ? testrun_charging() : s_bat_chg;
    int level = testrun_battery() >= 0 ? testrun_battery() : s_bat_lvl;
    /* procent eller tid kvar till vänster om batteriet (Inställningar → psp5 → Batteri).
     * Tid kvar finns bara när batteriet laddas ur – annars visas procent. */
    char info[12] = "";
    if (g_battery && level >= 0) {
        int mins = (g_battery == 2 && !charging) ? s_bat_mins : -1;
        if (mins > 0)
            snprintf(info, sizeof(info), "%d:%02d", mins / 60, mins % 60);
        else
            snprintf(info, sizeof(info), "%d%%", level);
    }
    float iw = info[0] ? text_width(0.58f, 0, info) + 5 : 0;
    if (info[0])
        text_draw(bx - 5, 24.0f, 0.58f, 0, with_alpha(dim_fg, a), ALIGN_RIGHT, info);
    draw_battery(bx, 15.0f, level, charging, anim_time, a, iw, t, art_a);
    float status_left = bx - (charging ? 10 : 0) - iw;

    /* Enhetlig topprad för alla huvudflikar: Games, Apps, Library, Media */
    const char *names[4] = { L(S_TAB_GAMES), L(S_TAB_APPS), L(S_TAB_LIBRARY), L(S_TAB_MEDIA) };
    /* Keep the previous compact sizing: only the active item reserves its
     * label width. Interpolate item positions between both layouts to avoid snaps. */
    const float nav_fs = 0.62f;
    static float label_width[4];
    static const char *nav_lang_cached[4];
    if (nav_lang_cached[0] != names[0] || nav_lang_cached[1] != names[1] ||
        nav_lang_cached[2] != names[2] || nav_lang_cached[3] != names[3]) {
        for (int k = 0; k < 4; k++) {
            label_width[k] = text_width(nav_fs, 1, names[k]);
            nav_lang_cached[k] = names[k];
        }
    }
    float from_x[4], to_x[4], from_w[4], to_w[4];
    int current_group = in_settings ? -1 : top_nav_group(active_tab);
    int previous_group = in_settings ? -1 : top_nav_group(previous_tab);
    float p = smooth(progress);
    int direction = current_group >= 0 && previous_group >= 0 && current_group < previous_group ? -1 : 1;
    float from_cursor = 14.0f, to_cursor = 14.0f;
    for (int k = 0; k < 4; k++) {
        if (!top_group_visible(k)) {
            from_x[k] = from_cursor;
            to_x[k] = to_cursor;
            from_w[k] = to_w[k] = 0.0f;
            continue;
        }
        int from_active = previous_group == k;
        int to_active = current_group == k;
        from_x[k] = from_cursor;
        to_x[k] = to_cursor;
        from_w[k] = from_active ? 40.0f + label_width[k] : 26.0f;
        to_w[k] = to_active ? 40.0f + label_width[k] : 26.0f;
        from_cursor += from_w[k] + (from_active ? 8.0f : 4.0f);
        to_cursor += to_w[k] + (to_active ? 8.0f : 4.0f);
    }
    float x = lerpf(from_cursor, to_cursor, p);
    u32 idle_ic = ink_over_art(t, COLOR_ALPHA(t->ink ? t->ink->text_dim : TEXT_DIM, 240),
                               RGBA(209, 213, 219, 230), art_a);
    u32 active_ic = t->ink ? t->ink->sel_ink : RGBA(255, 255, 255, 255);
    u32 active_tx = THEME_INK(t, sel_ink, TEXT_MAIN);
    for (int k = 0; k < 4; k++) {
        if (!top_group_visible(k))
            continue;
        float selected = current_group == k ? (previous_group == k ? 1.0f : p)
                                             : previous_group == k ? 1.0f - p : 0.0f;
        float item_x = lerpf(from_x[k], to_x[k], p);
        float item_w = lerpf(from_w[k], to_w[k], p);
        if (selected > 0.0f)
            theme_sel_box(t, item_x, 9.0f, item_w, 22.0f, 11.0f,
                          with_alpha(pill_col, selected));
        draw_tab_icon(k, item_x + lerpf(13.0f, 17.0f, selected), 20.0f,
                      with_alpha(mix(idle_ic, active_ic, selected), a));
        if (selected > 0.0f) {
            float slide = current_group == k && previous_group != k ? direction * (1.0f - p) * 5.0f
                         : previous_group == k && current_group != k ? -direction * p * 5.0f : 0.0f;
            float visible = clampf(item_w - 40.0f, 0.0f, label_width[k]);
            if (visible > 0.5f) {
                float label_x = item_x + 29.0f + slide;
                gfx_clip(label_x, 10.0f, visible, 20.0f);
                text_draw(label_x, 24.5f, nav_fs, 1, with_alpha(active_tx, selected * a), ALIGN_LEFT, names[k]);
                gfx_clip_reset();
            }
        }
    }

    /* musik som spelas syns som en liten not med titeln i de andra flikarna */
    int cur = music_current();
    if ((in_settings || active_tab != TAB_MUSIC) && cur >= 0 && music_state() != MUSIC_STOPPED) {
        float right = status_left - 8, left = x + 4;
        if (right - left > 40) {
            static char line[100];
            static int line_for = -2, line_gen = -1;
            static float line_w;
            const Track *tr = music_track(cur);
            if (tr && (line_for != cur || line_gen != music_generation() || line_w != right - left)) {
                text_ellipsis(line, sizeof(line), tr->title, 0.5f, right - left - 16);
                line_for = cur;
                line_gen = music_generation();
                line_w = right - left;
            }
            float pulse = music_state() == MUSIC_PLAYING ? 0.75f + 0.25f * sinf(anim_time * 3) : 0.5f;
            float tw = text_width(0.5f, 0, line);
            u32 note_col = ink_over_art(t, t->ink ? t->ink->fg_hi : LIGHT, LIGHT, art_a);
            draw_note(right - tw - 8, 20.0f, 10, with_alpha(note_col, pulse * a));
            text_draw(right, 24.0f, 0.5f, 0, with_alpha(dim_fg, a), ALIGN_RIGHT, line);
        }
    }
}

void ui_draw_top_bar_for(int active_tab, int in_settings, float a, float anim_time, const Theme *t, float art_a)
{
    ui_draw_top_bar_transition(active_tab, active_tab, 1.0f, in_settings, a, anim_time, t, art_a);
}

void ui_draw_top_bar(int active_tab, int in_settings, float a, float anim_time)
{
    ui_draw_top_bar_for(active_tab, in_settings, a, anim_time, theme_cur(), 0.0f);
}

static void draw_top_bar(Ui *ui)
{
    ui_draw_top_bar_transition(ui->tab, ui->tab_prev, ui->tab_anim, 0, ui->intro, ui->time, theme_cur(),
                               ui_art_alpha(ui));
}

/* Placering för kortet på avståndet d från markeringen (0 = valt). */
static void card_geometry(float d, float *x, float *w, float *h, float *y)
{
    float t = clampf(fabsf(d), 0, 1);
    *w = lerpf(BIG_W, SMALL_W, t);
    *h = lerpf(BIG_H, SMALL_H, t);
    *y = lerpf(ROW_Y, ROW_Y + 3, t);
    if (d >= 1)
        *x = SMALL_X + (d - 1) * STEP;
    else if (d >= 0)
        *x = lerpf(MARGIN, SMALL_X, d);
    else if (d > -1)
        *x = lerpf(MARGIN, MARGIN - STEP, -d);
    else
        *x = MARGIN - STEP + (d + 1) * STEP;
}

static void draw_card(Ui *ui, int list_index, float x, float y, float w, float h, float focus, float alpha, float art_a,
                      u32 focus_glow)
{
    const Theme *th = theme_cur();
    IconSlot *slot = loader_icon(list_index);
    float r = lerpf(5.0f, BIG_R, (w - SMALL_W) / (BIG_W - SMALL_W));

    gfx_glow(x + 1, y + 3, w - 2, h - 2, 5 + 4 * focus, RGBA(0, 0, 0, (int)(130 * alpha)));
    if (focus_glow && focus > 0.01f)
        gfx_glow(x - 5.0f, y + 1.0f, w + 10.0f, h + 8.0f, 10.0f + 5.0f * focus,
                 COLOR_ALPHA(focus_glow, (int)((55.0f + 35.0f * focus) * alpha)));

    float shown = 0;
    if (slot && slot->state == SLOT_READY) {
        slot->shown = clampf(slot->shown + 1.0f / 9.0f, 0, 1); /* ~150 ms intoning */
        shown = slot->shown;
    }
    if (shown < 1) {
        /* platshållare: mörkt kort med initial, andas svagt medan den laddas */
        int loading = !slot || slot->state == SLOT_EMPTY || slot->state == SLOT_LOADING;
        float b = loading ? 0.5f + 0.5f * sinf(ui->time * 4.0f + list_index) : 0;
        float pa = alpha * (1 - shown);
        u32 cc = th->card; /* temats färg, andas medan bilden laddas */
        gfx_round_rect(x, y, w, h, r, RGBA((cc & 0xFF) + (int)(10 * b), ((cc >> 8) & 0xFF) + (int)(10 * b),
                                           ((cc >> 16) & 0xFF) + (int)(12 * b), (int)(235 * pa)));
        const char *t = ui->list->items[list_index].title;
        char initial[2] = { (t[0] >= 'a' && t[0] <= 'z') ? t[0] - 32 : t[0], 0 };
        if ((u8)initial[0] < 0x80 && initial[0]) {
            u32 init_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(200 * pa))
                                   : RGBA(205, 208, 220, (int)(200 * pa));
            text_draw(x + w / 2, y + h / 2 + 8 * (w / BIG_W), 1.1f * (w / BIG_W), 0,
                      init_col, ALIGN_CENTER, initial);
        }
    }
    if (shown > 0) {
        int tint = (int)lerpf(200, 255, focus);
        gfx_tex(slot->tex, x, y, w, h, RGBA(tint, tint, tint, (int)(255 * alpha * shown)));
    }
    /* spelets video (ICON1.PMF) över ikonen på valt kort */
    int vx, vy, vw, vh;
    Texture *video = focus > 0.5f && ui->preview_anim > 0
                     ? preview_frame_sub(list_index, &vx, &vy, &vw, &vh) : NULL;
    if (video)
        gfx_tex_sub(video, (float)vx, (float)vy, (float)vw, (float)vh,
                    x, y, w, h, RGBA(255, 255, 255, (int)(255 * alpha * smooth(ui->preview_anim))));

    /* fäst: en liten nål i övre högra hörnet */
    if (meta(list_index)->pinned) {
        float s = w / BIG_W, bx = x + w - 8 * s - 2, by = y + 8 * s + 2;
        gfx_circle(bx, by, 6.5f * s, RGBA(18, 18, 22, (int)(200 * alpha)));
        gfx_circle(bx, by - 1.4f * s, 2.4f * s, RGBA(240, 240, 244, (int)(255 * alpha)));
        gfx_rect(bx - 0.6f * s, by - 0.5f * s, 1.2f * s, 4.2f * s, RGBA(240, 240, 244, (int)(255 * alpha)));
    }

    /* Selection stays visible through the larger card, brightness, and soft shadow. */
}

/* PS5 Game Library-kortet: 3×2-rutnät + liten handkontroll med valfri hörnradie. */
static void draw_library_card_r(Ui *ui, float x, float y, float w, float h, float r, float focus, float alpha)
{
    (void)ui;
    const Theme *th = theme_cur();
    float s = w / BIG_W;
    gfx_glow(x + 1, y + 3, w - 2, h - 2, 5 + 4 * focus, RGBA(0, 0, 0, (int)(130 * alpha)));
    u32 cc = th->card;
    u32 fill = th->ink ? COLOR_ALPHA(th->ink->panel, (int)(245 * alpha))
                       : RGBA((cc & 0xFF) + 4, ((cc >> 8) & 0xFF) + 5, ((cc >> 16) & 0xFF) + 8, (int)(238 * alpha));
    gfx_round_rect(x, y, w, h, r, fill);

    float cx = x + w / 2, cy = y + h / 2;
    u32 ic = th->ink ? COLOR_ALPHA(th->ink->fg_hi, (int)((185 + 65 * focus) * alpha))
                     : RGBA(240, 242, 248, (int)((185 + 65 * focus) * alpha));
    draw_large_mask_icon(UI_ICON_LIBRARY_GAME, cx, cy, 54.0f * s, ic);

}

static void draw_library_card(Ui *ui, float x, float y, float w, float h, float focus, float alpha)
{
    float r = lerpf(5.0f, BIG_R, (w - SMALL_W) / (BIG_W - SMALL_W));
    draw_library_card_r(ui, x, y, w, h, r, focus, alpha);
}

static void draw_row(Ui *ui)
{
    const LoaderView *v = view(ui);
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float launch = ui->launch < 0 || ui->launch_from_popup ? 0 : smooth(ui->launch);
    float row_alpha = ui->intro * smooth(ui->tab_anim);
    int has_lib = row_has_library_card(ui->tab, v->count);
    int total = has_lib ? v->count + 1 : v->count; /* +1 för Spelbibliotek-kortet längst till höger */
    int first = (int)floorf(ui->pos) - 2, last = (int)floorf(ui->pos) + 8;
    if (first < 0) first = 0;
    if (last > total - 1) last = total - 1;

    /* närmast markeringen ritas sist, så att det stora kortet hamnar överst */
    int nearest = (int)floorf(ui->pos + 0.5f);
    for (int pass = 0; pass < 2; pass++) {
        for (int p = last; p >= first; p--) {
            if ((p == nearest) != (pass == 1))
                continue;
            float d = p - ui->pos;
            float x, y, w, h;
            card_geometry(d, &x, &w, &h, &y);
            float focus = 1 - clampf(fabsf(d), 0, 1);
            float alpha = row_alpha * (d < -0.5f ? clampf(1.5f + d, 0, 1) : 1); /* bleknar ut åt vänster */
            if (p == ui->sel[ui->tab] && launch > 0) {
                /* startanimation: kortet växer mot skärmens mitt */
                float grow = 1 + launch * 1.6f;
                float cx = lerpf(x + w / 2, SCREEN_W / 2, launch), cy = lerpf(y + h / 2, SCREEN_H / 2, launch);
                w *= grow;
                h *= grow;
                x = cx - w / 2;
                y = cy - h / 2;
            } else {
                alpha *= 1 - launch;
            }
            if (x > SCREEN_W || x + w < 0 || alpha <= 0.01f)
                continue;
            if (has_lib && p == v->count) {
                draw_library_card(ui, x, y, w, h, focus, alpha);
                continue;
            }
            if (ui->moving && p == ui->sel[ui->tab]) { /* Flytta: kortet lyfts, med pilar åt båda hållen */
                y -= 5;
                float ay = y + h / 2, pa = alpha * (0.6f + 0.4f * sinf(ui->time * 5));
                float l[6] = { x - 13, ay, x - 7, ay - 6, x - 7, ay + 6 };
                float r[6] = { x + w + 13, ay, x + w + 7, ay - 6, x + w + 7, ay + 6 };
                u32 arr = ink_over_art(th, th->ink ? th->ink->fg_hi : LIGHT, LIGHT, art_a);
                gfx_fan(x - 9, ay, l, 3, with_alpha(arr, pa));
                gfx_fan(x + w + 9, ay, r, 3, with_alpha(arr, pa));
            }
            draw_card(ui, v->idx[p], x, y, w, h, focus, alpha, art_a, 0);
        }
    }
}

/* Games-skärmen: ett valt spel till vänster och fem nästa spel till höger.
 * Ikonerna och urvalet kommer från samma loader och lista som den äldre raden. */
static const char *type_name(u32 t);

/* Vertical bottom scrim whose bottom corners follow the card corner radius r cleanly. */
static void draw_card_scrim(float x, float y, float w, float h, float r, float sh, int max_alpha)
{
    if (max_alpha <= 0)
        return;
    if (r > sh)
        r = sh;
    float sy = y + h - sh, by = y + h - r;
    u32 top_c = RGBA(0, 0, 0, 0);
    u32 mid_c = RGBA(0, 0, 0, (int)(max_alpha * ((sh - r) / sh)));
    if (by > sy)
        gfx_gradient_v(x, sy, w, by - sy, top_c, mid_c);
    const int steps = 4;
    float prev_y = by, prev_dx = 0;
    u32 prev_c = mid_c;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / steps;
        float ny = by + t * r;
        float dx = r * (1.0f - sqrtf(fmaxf(0.0f, 1.0f - t * t)));
        u32 nc = RGBA(0, 0, 0, (int)(max_alpha * ((sh - r + t * r) / sh)));
        float xy[8] = { x + prev_dx, prev_y, x + w - prev_dx, prev_y,
                        x + dx, ny, x + w - dx, ny };
        u32 cols[4] = { prev_c, prev_c, nc, nc };
        gfx_quad(xy, cols);
        prev_y = ny;
        prev_dx = dx;
        prev_c = nc;
    }
}

static float draw_meta_badge(float x, float y, const char *label, float a)
{
    const Theme *t = theme_cur();
    float bw = text_width(0.42f, 1, label) + 12.0f;
    gfx_round_rect(x, y, bw, 12.0f, 3.0f,
                   t->ink ? COLOR_ALPHA(t->ink->pill_fill, (int)(242 * a)) : RGBA(255, 255, 255, (int)(242 * a)));
    text_draw(x + bw / 2.0f, y + 8.5f, 0.42f, 1, with_alpha(THEME_INK(t, pill_ink, DARK), a), ALIGN_CENTER, label);
    return bw;
}

void ui_draw_footer_bar(float a)
{
    if (a <= 0.01f)
        return;
    const Theme *t = theme_cur();
    u32 bg = t->ink            ? COLOR_ALPHA(t->ink->panel, (int)(242 * a))
           : g_theme == 0      ? RGBA(11, 15, 22, (int)(226 * a))
                               : RGBA(10, 12, 18, (int)(205 * a));
    u32 line = t->ink          ? COLOR_ALPHA(t->ink->border, (int)(235 * a))
             : g_theme == 0    ? RGBA(44, 56, 74, (int)(190 * a))
                               : COLOR_ALPHA(t->accent, (int)(110 * a));
    gfx_rect(0.0f, FOOTER_Y, SCREEN_W, SCREEN_H - FOOTER_Y, bg);
    gfx_rect(0.0f, FOOTER_Y, SCREEN_W, 1.0f, line);
}

void ui_draw_scrollbar(float x, float y, float h, float scroll, float visible, float total, float alpha)
{
    if (total <= visible || h <= 4.0f || alpha <= 0.01f)
        return;
    const Theme *t = theme_cur();
    float th = clampf(h * visible / total, 12.0f, h);
    float max_s = total - visible;
    float frac = max_s > 0.0f ? clampf(scroll / max_s, 0.0f, 1.0f) : 0.0f;
    float ty = y + (h - th) * frac;
    u32 track = t->ink ? COLOR_ALPHA(t->ink->border, (int)(75 * alpha)) : RGBA(255, 255, 255, (int)(28 * alpha));
    u32 thumb = t->ink ? COLOR_ALPHA(t->ink->shadow, (int)(165 * alpha)) : RGBA(255, 255, 255, (int)(95 * alpha));
    gfx_round_rect(x, y, 3.0f, h, 1.5f, track);
    gfx_round_rect(x, ty, 3.0f, th, 1.5f, thumb);
}

static float hints_total_width(const Ui *ui);

static void games_card_geom(float d, float *x, float *y, float *w, float *h, float *r, float *alpha_mul)
{
    const float hx = LIB_MARGIN, hy = 40.0f, hw = (float)ICON_W, hh = (float)ICON_H, hr = 7.0f;
    const float x0 = 176.0f, cy = 40.0f, cw = 90.0f, ch = 50.0f, cr = 4.5f, gap = 9.0f;
    if (d < 0.0f) {
        float t = clampf(-d, 0.0f, 1.0f);
        *w = lerpf(hw, 108.0f, t);
        *h = lerpf(hh, 60.0f, t);
        *x = lerpf(hx, hx - 92.0f, t);
        *y = hy + (hh - *h) * 0.5f;
        *r = lerpf(hr, 5.5f, t);
        *alpha_mul = clampf(1.0f + d * 1.15f, 0.0f, 1.0f);
    } else if (d < 1.0f) {
        *x = lerpf(hx, x0, d);
        *y = hy;
        *w = lerpf(hw, cw, d);
        *h = lerpf(hh, ch, d);
        *r = lerpf(hr, cr, d);
        *alpha_mul = 1.0f;
    } else {
        *x = x0 + (d - 1.0f) * (cw + gap);
        *y = cy;
        *w = cw;
        *h = ch;
        *r = cr;
        *alpha_mul = d > 3.0f ? clampf((3.75f - d) / 0.75f, 0.0f, 1.0f) : 1.0f;
    }
}

static void draw_games_card(Ui *ui, int list_index, int is_library, float x, float y, float w, float h,
                            float r, float focus, float alpha, float ring_alpha, float art_a)
{
    const Theme *th = theme_cur();
    float f = smooth(focus);
    if (is_library) {
        /* Pass focus=0 so the shared PS5 selection ring scales uniformly during card transitions. */
        draw_library_card_r(ui, x, y, w, h, r, 0, alpha);
    } else {
        gfx_glow(x, y + lerpf(2.0f, 3.0f, f), w, h, lerpf(4.0f, 8.0f, f),
                 RGBA(0, 0, 0, (int)(lerpf(85.0f, 125.0f, f) * alpha)));
        IconSlot *slot = loader_icon(list_index);
        float shown = 0.0f;
        if (slot && slot->state == SLOT_READY && slot->tex) {
            slot->shown = clampf(slot->shown + 1.0f / 9.0f, 0.0f, 1.0f);
            shown = slot->shown;
        }
        if (shown < 1.0f) {
            float pa = alpha * (1.0f - shown);
            gfx_round_rect(x, y, w, h, r, with_alpha(th->card, pa));
            const char *title = ui->list->items[list_index].title;
            char initial[2] = { (title[0] >= 'a' && title[0] <= 'z') ? title[0] - 32 : title[0], 0 };
            if ((u8)initial[0] < 0x80 && initial[0] && pa > 0.02f) {
                float s = w / (float)ICON_W;
                text_draw(x + w * 0.5f, y + h * 0.5f + 9.0f * s, 1.3f * s, 1,
                          with_alpha(THEME_INK(th, text, TEXT_MAIN), pa), ALIGN_CENTER, initial);
            }
        }
        if (shown > 0.0f) {
            int tint = (int)lerpf(238.0f, 255.0f, f);
            gfx_tex(slot->tex, x, y, w, h, RGBA(tint, tint, tint, (int)(255.0f * alpha * shown)));
        }
        int vx, vy, vw, vh;
        Texture *video = focus > 0.5f && ui->preview_anim > 0
                         ? preview_frame_sub(list_index, &vx, &vy, &vw, &vh) : NULL;
        if (video)
            gfx_tex_sub(video, (float)vx, (float)vy, (float)vw, (float)vh,
                        x, y, w, h, RGBA(255, 255, 255, (int)(255.0f * alpha * smooth(ui->preview_anim))));
        if (meta(list_index)->pinned) {
            float s = w / (float)ICON_W, px = x + w - 10.0f * s, py = y + 10.0f * s;
            gfx_circle(px, py, 6.0f * s, RGBA(18, 18, 22, (int)(200.0f * alpha)));
            gfx_circle(px, py - 1.3f * s, 2.2f * s, RGBA(240, 240, 244, (int)(255.0f * alpha)));
            gfx_rect(px - 0.5f * s, py - 0.5f * s, 1.0f * s, 3.8f * s, RGBA(240, 240, 244, (int)(255.0f * alpha)));
        }
    }

    if (is_library && f < 0.99f) {
        float la = alpha * (1.0f - f);
        draw_card_scrim(x, y, w, h, r, 17.0f, (int)(205.0f * la));
        text_draw(x + w * 0.5f, y + h - 5.0f, 0.38f, 1,
                  with_alpha(THEME_INK(th, text_inverse, TEXT_MAIN), la), ALIGN_CENTER, L(S_TAB_LIBRARY));
    }

    if (ring_alpha > 0.02f && focus > 0.05f) {
        u32 ring_col = th->ink ? th->ink->sel_edge : LIGHT;
        gfx_ring(x - 1.5f, y - 1.5f, w + 3.0f, h + 3.0f, r + 1.5f,
                 with_alpha(ring_col, ring_alpha * focus * 0.92f));
    }
}

static void draw_games_redesign(Ui *ui)
{
    const LoaderView *v = view(ui);
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float a = ui->intro * smooth(ui->tab_anim);
    float launch = ui->launch < 0 || ui->launch_from_popup ? 0 : smooth(ui->launch);
    float ui_a = a * (1.0f - smooth(launch * 2.0f));
    if (!v->count)
        return;

    int has_lib = row_has_library_card(ui->tab, v->count);
    int max_sel = has_lib ? v->count : v->count - 1;
    int sel = ui->sel[ui->tab];
    if (sel < 0) sel = 0;
    if (sel > max_sel) sel = max_sel;

    int total = has_lib ? v->count + 1 : v->count; /* +1 för Spelbibliotek-kortet längst till höger */
    int first = (int)floorf(ui->pos) - 1, last = (int)floorf(ui->pos) + 4;
    if (first < 0) first = 0;
    if (last > total - 1) last = total - 1;
    int nearest = ui->moving || launch > 0.0f ? sel : (int)floorf(ui->pos + 0.5f);

    for (int pass = 0; pass < 2; pass++) {
        for (int p = last; p >= first; p--) {
            if ((p == nearest) != (pass == 1))
                continue;
            float d = (ui->moving && p == sel) ? 0.0f : (float)p - ui->pos;
            float x, y, w, h, r, amul;
            games_card_geom(d, &x, &y, &w, &h, &r, &amul);
            if (ui->moving && p == sel)
                y -= 3.5f;
            float focus = clampf(1.0f - fabsf(d), 0.0f, 1.0f);
            float alpha = a * amul;
            float ring_a = alpha;
            if (launch > 0.0f) {
                if (p == sel) {
                    float grow = 1.0f + launch * 1.4f;
                    float cx = lerpf(x + w * 0.5f, SCREEN_W * 0.5f, launch);
                    float cy = lerpf(y + h * 0.5f, SCREEN_H * 0.5f, launch);
                    w *= grow;
                    h *= grow;
                    x = cx - w * 0.5f;
                    y = cy - h * 0.5f;
                    r *= grow;
                    alpha = ui->intro * (1.0f - smooth(fmaxf(0.0f, launch - 0.15f) * 1.3f));
                    ring_a = alpha * (1.0f - smooth(launch * 2.5f));
                } else {
                    alpha *= 1.0f - smooth(launch * 1.5f);
                    ring_a = 0.0f;
                }
            }
            if ((p != sel || launch <= 0.0f) && (x > SCREEN_W || x + w < -8.0f || alpha <= 0.01f))
                continue;
            int lib_card = has_lib && p == v->count;
            draw_games_card(ui, lib_card ? -1 : v->idx[p], lib_card, x, y, w, h, r, focus, alpha, ring_a, art_a);
        }
    }

    int is_library = has_lib && sel == v->count;
    int selected = is_library ? -1 : v->idx[sel];
    float la = smooth(ui->label_anim);
    const char *raw_title = is_library ? L(S_TAB_LIBRARY) : ui->list->items[selected].title;
    int active_cat = ui->cat[ui->tab];
    const char *cat_lbl = active_cat > 0 ? cat_title(active_cat) : NULL;
    float cat_w = cat_lbl ? text_width(0.46f, 0, cat_lbl) + 14.0f : 0.0f;
    static char gr_name[96], gr_src[128];
    static int gr_for = -2, gr_cat = -1;
    static float gr_sz;
    float name_w = (SCREEN_W - 2.0f * LIB_MARGIN) - (cat_lbl ? cat_w + 12.0f : 0.0f);
    if (gr_for != selected || gr_cat != active_cat || strcmp(gr_src, raw_title) != 0) {
        snprintf(gr_src, sizeof(gr_src), "%s", raw_title);
        text_ellipsis(gr_name, sizeof(gr_name), raw_title, 0.66f, name_w);
        gr_sz = text_fit(0.66f, 0.48f, 1, name_w, gr_name);
        gr_for = selected;
        gr_cat = active_cat;
    }
    float title_x = LIB_MARGIN + (1.0f - la) * 14.0f;
    u32 title_col = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    text_draw(title_x, 138.0f, gr_sz, 1,
              with_alpha(title_col, ui_a * la), ALIGN_LEFT, gr_name);
    if (cat_lbl) {
        float cx_p = title_x + text_width(gr_sz, 1, gr_name) + 10.0f;
        float cy_p = 124.5f;
        u32 cpill = th->ink      ? COLOR_ALPHA(th->ink->pill_fill, (int)(220 * ui_a))
                  : g_theme == 0 ? RGBA(37, 84, 150, (int)(200 * ui_a))
                                 : COLOR_ALPHA(theme_toggle_on(th), (int)(200 * ui_a));
        gfx_round_rect(cx_p, cy_p, cat_w, 16.0f, 8.0f, cpill);
        text_draw(cx_p + 7.0f, cy_p + 11.5f, 0.46f, 0,
                  with_alpha(THEME_INK(th, pill_ink, TEXT_MAIN), ui_a), ALIGN_LEFT, cat_lbl);
    }

    int confirm = ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS;
    float fy = 257.0f;
    u32 foot_dim = th->ink ? COLOR_ALPHA(th->ink->text_dim, (int)(240 * ui_a)) : RGBA(203, 213, 225, (int)(225 * ui_a));
    if (is_library) {
        char count[24];
        snprintf(count, sizeof(count), "%d", ui->views[TAB_LIBRARY].count);
        float bw = draw_meta_badge(LIB_MARGIN, 251.0f, "LIB", ui_a);
        text_draw(LIB_MARGIN + bw + 8.0f, 260.5f, 0.54f, 0, foot_dim, ALIGN_LEFT, count);
        return;
    }

    const Entry *e = &ui->list->items[selected];
    if (!ui->moving) {
        float lx = LIB_MARGIN;
        float bw = draw_meta_badge(lx, 251.0f, type_name(e->type), ui_a);
        lx += bw + 8.0f;
        if (e->type != ENTRY_HOMEBREW && e->game_id[0]) {
            text_draw(lx, 260.5f, 0.54f, 0, foot_dim, ALIGN_LEFT, e->game_id);
            lx += text_width(0.54f, 0, e->game_id) + 14.0f;
        }
        {
            float oa = ui_a * (1.0f - smooth(ui->menu_anim));
            float max_opt = SCREEN_W - LIB_MARGIN - hints_total_width(ui) - 14.0f - (lx + 17.0f);
            if (oa > 0.02f) {
                if (max_opt >= 30.0f) {
                    float osz = text_fit(0.56f, 0.40f, 0, max_opt, L(S_OPTIONS));
                    theme_button(th, lx + 6.5f, fy, 6.5f, BTN_SQUARE, 0,
                                 with_alpha(LIGHT, 0.96f * oa), with_alpha(DARK, oa));
                    u32 opt_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * oa))
                                          : RGBA(218, 224, 235, (int)(238 * oa));
                    text_draw(lx + 17.0f, fy + 4.5f, osz, 0, opt_col, ALIGN_LEFT, L(S_OPTIONS));
                } else {
                    /* Footer is crowded (e.g. SELECT Categories active): keep Options reachable above footer. */
                    const char *olbl = L(S_OPTIONS);
                    float ow = 13.0f + 5.0f + text_width(0.52f, 0, olbl) + 16.0f;
                    float ox = LIB_MARGIN, oy = FOOTER_Y - 22.0f;
                    u32 pill_br = th->ink ? COLOR_ALPHA(th->ink->border, (int)(210 * oa))
                                          : RGBA(255, 255, 255, (int)(45 * oa));
                    u32 pill_bg = th->ink && !th->ink->dark && art_a <= 0.3f
                                ? COLOR_ALPHA(th->ink->panel, (int)(232 * oa))
                                : RGBA(0, 0, 0, (int)(145 * oa));
                    gfx_round_rect(ox, oy, ow, 18.0f, 9.0f, pill_br);
                    gfx_round_rect(ox + 1.0f, oy + 1.0f, ow - 2.0f, 16.0f, 8.0f, pill_bg);
                    theme_button(th, ox + 12.5f, oy + 9.0f, 5.5f, BTN_SQUARE,
                                 art_a > 0.3f || !th->ink || th->ink->dark,
                                 with_alpha(LIGHT, 0.96f * oa), with_alpha(DARK, oa));
                    u32 opt_col = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
                    text_draw(ox + 21.5f, oy + 12.5f, 0.52f, 0, with_alpha(opt_col, oa), ALIGN_LEFT, olbl);
                }
            }
        }
    } else {
        float hx = LIB_MARGIN, hy = 40.0f - 3.5f, hw = (float)ICON_W, hh = (float)ICON_H;
        float ay = hy + hh / 2.0f, pa = ui_a * (0.6f + 0.4f * sinf(ui->time * 5.0f));
        float ltri[6] = { hx - 12.0f, ay, hx - 6.0f, ay - 6.0f, hx - 6.0f, ay + 6.0f };
        float rtri[6] = { hx + hw + 12.0f, ay, hx + hw + 6.0f, ay - 6.0f, hx + hw + 6.0f, ay + 6.0f };
        u32 card_arr = ink_over_art(th, th->ink ? th->ink->fg_hi : LIGHT, LIGHT, art_a);
        gfx_fan(hx - 8.0f, ay, ltri, 3, with_alpha(card_arr, pa));
        gfx_fan(hx + hw + 8.0f, ay, rtri, 3, with_alpha(card_arr, pa));

        /* Flytta-läge: lägg kontrollerna i fotlisten precis som i biblioteket */
        float hx_f = LIB_MARGIN;
        u32 foot_arr = THEME_INK(th, fg_hi, LIGHT);
        u32 foot_tx = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * ui_a)) : RGBA(218, 224, 235, (int)(238 * ui_a));
        float l[6] = { hx_f, fy, hx_f + 6.0f, fy - 4.5f, hx_f + 6.0f, fy + 4.5f };
        gfx_fan(hx_f + 3.0f, fy, l, 3, with_alpha(foot_arr, 0.94f * ui_a));
        float r[6] = { hx_f + 15.0f, fy, hx_f + 9.0f, fy - 4.5f, hx_f + 9.0f, fy + 4.5f };
        gfx_fan(hx_f + 12.0f, fy, r, 3, with_alpha(foot_arr, 0.94f * ui_a));
        hx_f += 20.0f;
        text_draw(hx_f, fy + 4.5f, 0.56f, 0, foot_tx, ALIGN_LEFT, L(S_F_MOVE));
        hx_f += text_width(0.56f, 0, L(S_F_MOVE)) + 14.0f;
        theme_button(th, hx_f + 6.5f, fy, 6.5f, confirm, 0, with_alpha(LIGHT, 0.96f * ui_a), with_alpha(DARK, ui_a));
        text_draw(hx_f + 17.0f, fy + 4.5f, 0.56f, 0, foot_tx, ALIGN_LEFT, L(S_F_DONE));
    }
}

static const char *type_name(u32 t)
{
    switch (t) {
    case ENTRY_ISO:      return "PSP";
    case ENTRY_HOMEBREW: return "APP";
    case ENTRY_PSN:      return "PSN";
    case ENTRY_POPS:     return "PS1";
    case ENTRY_UMD:      return "UMD";
    }
    return "";
}

static void draw_details(Ui *ui)
{
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float fade = ui->intro * smooth(ui->tab_anim) * (ui->launch < 0 ? 1 : 1 - smooth(ui->launch * 2));
    if (fade <= 0)
        return;

    u32 title_col = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 dim_col = ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);

    /* Spelbibliotek-kortet längst till höger i Spel-raden */
    if (ui->tab == TAB_GAMES && row_has_library_card(ui->tab, view(ui)->count) && ui->sel[TAB_GAMES] == view(ui)->count) {
        float la = smooth(ui->label_anim);
        text_draw(SMALL_X + (1 - la) * 8, LABEL_Y, ui->label_size, 0, with_alpha(title_col, la * fade),
                  ALIGN_LEFT, ui->label);
        const char *badge = "LIB";
        float bw = text_width(0.5f, 1, badge) + 12, y = 206;
        gfx_round_rect(MARGIN, y, bw, 15, 3, with_alpha(THEME_INK(th, pill_fill, LIGHT), 0.92f * fade));
        text_draw(MARGIN + bw / 2, y + 11, 0.5f, 1, with_alpha(THEME_INK(th, pill_ink, DARK), fade), ALIGN_CENTER, badge);
        char cnt[32];
        snprintf(cnt, sizeof(cnt), "%d", ui->views[TAB_LIBRARY].count);
        text_draw(MARGIN + bw + 8, y + 11.5f, 0.62f, 0, with_alpha(dim_col, fade), ALIGN_LEFT, cnt);

        const char *open = L(S_F_OPEN);
        float bx = MARGIN, by = 233, bh = 26;
        float tw = text_width(0.66f, 0, open);
        float w = 8 + 16 + 8 + tw + 14;
        gfx_glow(bx, by + 2, w, bh, 6, RGBA(0, 0, 0, (int)(110 * fade)));
        gfx_round_rect(bx, by, w, bh, bh / 2, with_alpha(THEME_INK(th, pill_fill, LIGHT), 0.95f * fade));
        theme_button(th, bx + 16, by + bh / 2, 8, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 1,
                     with_alpha(DARK, fade), with_alpha(LIGHT, fade));
        text_draw(bx + 32, by + 17.5f, 0.66f, 0, with_alpha(THEME_INK(th, pill_ink, DARK), fade), ALIGN_LEFT, open);
        return;
    }

    int i = ui_selected(ui);
    if (i < 0)
        return;
    const Entry *e = &ui->list->items[i];

    /* spelets logga (PIC0) till vänster under kortet, som titelloggan på PS5 – nederkanten
     * står fast ovanför typetiketten */
    if (ui->logo_cur && ui->bg_index == i) {
        Texture *lg = ui->logo_cur;
        float la = fade * smooth(ui->bg_fade) * (1 - smooth(ui->menu_anim));
        gfx_tex(lg, MARGIN, 198 - lg->h, lg->w, lg->h, RGBA(255, 255, 255, (int)(255 * la)));
    }

    /* titeln bredvid kortet glider in när markeringen byts */
    float la = smooth(ui->label_anim);
    text_draw(SMALL_X + (1 - la) * 8, LABEL_Y, ui->label_size, 0, with_alpha(title_col, la * fade),
              ALIGN_LEFT, ui->label);

    /* nere till vänster: typetikett, spel-ID och startknapp (i linje med knapptipsen på y = 246) */
    const char *type = type_name(e->type);
    float bw = text_width(0.5f, 1, type) + 12;
    float y = 206;
    gfx_round_rect(MARGIN, y, bw, 15, 3, with_alpha(THEME_INK(th, pill_fill, LIGHT), 0.92f * fade));
    text_draw(MARGIN + bw / 2, y + 11, 0.5f, 1, with_alpha(THEME_INK(th, pill_ink, DARK), fade), ALIGN_CENTER, type);
    if (e->type != ENTRY_HOMEBREW && e->game_id[0])
        text_draw(MARGIN + bw + 8, y + 11.5f, 0.62f, 0, with_alpha(dim_col, fade), ALIGN_LEFT, e->game_id);

    if (ui->moving) { /* Flytta: ◀ ▶ Flytta   ✕ Klart i stället för Starta */
        float hx = MARGIN, hy = 246;
        float l[6] = { hx, hy, hx + 6, hy - 4.5f, hx + 6, hy + 4.5f };
        float r[6] = { hx + 15, hy, hx + 9, hy - 4.5f, hx + 9, hy + 4.5f };
        u32 arr = ink_over_art(th, th->ink ? th->ink->fg_hi : LIGHT, LIGHT, art_a);
        gfx_fan(hx + 3, hy, l, 3, with_alpha(arr, 0.9f * fade));
        gfx_fan(hx + 12, hy, r, 3, with_alpha(arr, 0.9f * fade));
        hx += 21;
        text_draw(hx, hy + 4.5f, 0.6f, 0, with_alpha(title_col, fade), ALIGN_LEFT, L(S_F_MOVE));
        hx += text_width(0.6f, 0, L(S_F_MOVE)) + 14;
        theme_button(th, hx + 6.5f, hy, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, art_a > 0.3f,
                     with_alpha(LIGHT, 0.9f * fade), with_alpha(DARK, fade));
        text_draw(hx + 17, hy + 4.5f, 0.6f, 0, with_alpha(title_col, fade), ALIGN_LEFT, L(S_F_DONE));
        return;
    }
    const char *go = L(S_LAUNCH);
    float bx = MARGIN, by = 233, bh = 26;
    float tw = text_width(0.66f, 0, go);
    float w = 8 + 16 + 8 + tw + 14;
    gfx_glow(bx, by + 2, w, bh, 6, RGBA(0, 0, 0, (int)(110 * fade)));
    gfx_round_rect(bx, by, w, bh, bh / 2, with_alpha(THEME_INK(th, pill_fill, LIGHT), 0.95f * fade));
    theme_button(th, bx + 8 + 8, by + bh / 2, 8, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 1,
                 with_alpha(DARK, fade), with_alpha(LIGHT, fade));
    text_draw(bx + 32, by + 17.5f, 0.66f, 0, with_alpha(THEME_INK(th, pill_ink, DARK), fade), ALIGN_LEFT, go);

    /* □ Alternativ (inte för UMD-skivan) – på samma y = 246 som L R-tipsen till höger */
    float oa = fade * (1 - smooth(ui->menu_anim));
    float mx = bx + w + 16, my = by + bh / 2;
    float ow = 13 + 6 + text_width(0.6f, 0, L(S_OPTIONS));
    gfx_round_rect(mx - 9, my - 11, ow + 18, 22, 11,
                   th->ink && !th->ink->dark && art_a <= 0.3f ? COLOR_ALPHA(th->ink->panel, (int)(225 * oa)) : RGBA(0, 0, 0, (int)(120 * oa)));
    theme_button(th, mx + 6.5f, my, 6.5f, BTN_SQUARE, art_a > 0.3f, with_alpha(LIGHT, 0.9f * oa), with_alpha(DARK, oa));
    text_draw(mx + 19, my + 4.5f, 0.6f, 0, with_alpha(title_col, oa), ALIGN_LEFT, L(S_OPTIONS));
}

/* Media-raden: tre PS5-kort för Musik, Bilder och Videor i samma stil som Games/Apps */
static void draw_media_card(int kind, float x, float y, float w, float h, float r, float focus, float alpha)
{
    const Theme *th = theme_cur();
    float s = w / (float)ICON_W;
    float f = smooth(focus);
    gfx_glow(x, y + lerpf(2.0f, 3.0f, f), w, h, lerpf(4.0f, 8.0f, f),
             RGBA(0, 0, 0, (int)(lerpf(85.0f, 125.0f, f) * alpha)));
    u32 cc = th->card;
    u32 bg = th->ink ? COLOR_ALPHA(th->ink->panel, (int)(242 * alpha))
                     : RGBA((cc & 0xFF) + 6, ((cc >> 8) & 0xFF) + 7, ((cc >> 16) & 0xFF) + 12, (int)(238 * alpha));
    gfx_round_rect(x, y, w, h, r, bg);
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    u32 ic = COLOR_ALPHA(theme_toggle_on(th), (int)((185 + 65 * f) * alpha));
    static const int media_icons[3] = { UI_ICON_MEDIA_MUSIC, UI_ICON_MEDIA_IMAGE, UI_ICON_MEDIA_VIDEO };
    draw_large_mask_icon(media_icons[kind], cx, cy, 58.0f * s, ic);
    if (alpha > 0.02f && focus > 0.05f) {
        u32 ring_col = th->ink ? th->ink->sel_edge : LIGHT;
        gfx_ring(x - 1.5f, y - 1.5f, w + 3.0f, h + 3.0f, r + 1.5f,
                 with_alpha(ring_col, alpha * focus * 0.92f));
    }
}

static void draw_media_row(Ui *ui)
{
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float row_alpha = ui->intro * smooth(ui->tab_anim);
    int kinds[3];
    int nm = media_visible_kinds(kinds);
    int nearest = (int)floorf(ui->pos + 0.5f);
    for (int pass = 0; pass < 2; pass++) {
        for (int p = nm - 1; p >= 0; p--) {
            if ((p == nearest) != (pass == 1))
                continue;
            float d = p - ui->pos;
            float x, y, w, h, r, amul;
            games_card_geom(d, &x, &y, &w, &h, &r, &amul);
            float focus = clampf(1.0f - fabsf(d), 0.0f, 1.0f);
            draw_media_card(kinds[p], x, y, w, h, r, focus, row_alpha * amul);
        }
    }

    u32 title_col = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 foot_dim = th->ink ? COLOR_ALPHA(th->ink->text_dim, (int)(240 * row_alpha)) : RGBA(203, 213, 225, (int)(225 * row_alpha));
    float la = smooth(ui->label_anim);
    text_draw(LIB_MARGIN + (1.0f - la) * 14.0f, 138.0f, 0.66f, 1,
              with_alpha(title_col, la * row_alpha), ALIGN_LEFT, ui->label);

    static const char *const badges[3] = { "MP3", "IMG", "VIDEO" };
    int counts[3] = { music_count(), s_npics, s_nvids };
    int sel = clampf(ui->sel[TAB_MEDIA], 0, nm - 1);
    int kind = kinds[sel];
    float bw = draw_meta_badge(LIB_MARGIN, 251.0f, badges[kind], row_alpha);
    char cnt[32];
    if (kind > 0 && media_loading())
        snprintf(cnt, sizeof(cnt), "...");
    else
        snprintf(cnt, sizeof(cnt), "%d", counts[kind]);
    text_draw(LIB_MARGIN + bw + 8.0f, 260.5f, 0.54f, 0, foot_dim, ALIGN_LEFT, cnt);
}

/* Alternativmenyn (□): en panel nere till vänster, över Starta-knappen, med kortets namn,
 * fäst, flytta, sortering och ✕ / ○ längst ner. */
static void draw_menu(Ui *ui)
{
    const Theme *th = theme_cur();
    float a = smooth(ui->menu_anim);
    int i = ui_selected(ui);
    if (a <= 0 || i < 0)
        return;
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(110 * a)));
    const float row = 26;
    float w = 214, h = 26 + ui->menu_rows * row + 34, x = MARGIN - 6, y = 258 - h + (1 - a) * 10;
    gfx_glow(x, y, w, h, 10, RGBA(0, 0, 0, (int)(150 * a)));
    if (th->ink) {
        gfx_round_rect(x, y, w, h, 9, COLOR_ALPHA(th->ink->border, (int)(255 * a)));
        gfx_round_rect(x + 1, y + 1, w - 2, h - 2, 8.2f, COLOR_ALPHA(th->ink->graphite, (int)(255 * a)));
    } else {
        gfx_round_rect(x, y, w, h, 9, RGBA(40, 41, 47, (int)(255 * a)));
    }

    char title[160];
    text_ellipsis(title, sizeof(title), ui->list->items[i].title, 0.5f, w - 24);
    u32 hdr = th->ink ? COLOR_ALPHA(th->ink->panel_alt, (int)(230 * a)) : with_alpha(TEXT_DIM, a);
    text_draw(x + 12, y + 18, 0.5f, 0, hdr, ALIGN_LEFT, title);

    u32 inv = THEME_INK(th, text_inverse, TEXT_MAIN);
    u32 sel_fg = THEME_INK(th, sel_ink, DARK);
    int items[8];
    int nitems = menu_items(ui, items);
    for (int k = 0; k < ui->menu_rows; k++) {
        char buf[64];
        const char *item = menu_label(ui, k, buf, sizeof(buf));
        int is_del = (k < nitems && items[k] == MI_DELETE);
        float ry = y + 26 + k * row;
        int sel = k == ui->menu_sel;
        if (is_del) {
            theme_action_box(th, x + 6, ry, w - 12, row - 2, 7, THEME_ACT_DANGER, sel,
                             COLOR_ALPHA(LIGHT, 242), 0, a);
            u32 col = sel ? theme_action_ink(th, THEME_ACT_DANGER, 1, RGBA(200, 50, 40, 255), POPUP_DANGER)
                          : POPUP_DANGER;
            text_draw(x + 16, ry + 17, text_fit(0.6f, 0.45f, 0, w - 32, item), 0,
                      with_alpha(col, a), ALIGN_LEFT, item);
        } else {
            if (sel)
                theme_sel_box(th, x + 6, ry, w - 12, row - 2, 7, with_alpha(LIGHT, 0.95f * a));
            text_draw(x + 16, ry + 17, text_fit(0.6f, 0.45f, 0, w - 32, item), 0,
                      with_alpha(sel ? sel_fg : inv, a), ALIGN_LEFT, item);
        }
    }

    float fx = x + 12, fy = y + h - 18;
    theme_button(th, fx + 6.5f, fy, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 1,
                 with_alpha(LIGHT, 0.9f * a), with_alpha(DARK, a));
    fx += 17;
    text_draw(fx, fy + 4.5f, 0.52f, 0, with_alpha(inv, a), ALIGN_LEFT, L(S_SELECT));
    fx += text_width(0.52f, 0, L(S_SELECT)) + 12;
    theme_button(th, fx + 6.5f, fy, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 1,
                 with_alpha(LIGHT, 0.9f * a), with_alpha(DARK, a));
    fx += 17;
    text_draw(fx, fy + 4.5f, 0.52f, 0, with_alpha(inv, a), ALIGN_LEFT, L(S_BACK));
}

static int is_shoulder_key(const char *key)
{
    return key && (key[0] == 'L' || key[0] == 'R') && key[1] == '\0';
}

static float key_cap_width(const char *key)
{
    if (is_shoulder_key(key))
        return (float)ICON_SHLD_W;
    float w = text_width(0.42f, 1, key) + 8.0f;
    return w < 14.0f ? 14.0f : w;
}

static float key_cap(float x, float y, const char *key, float a)
{
    const Theme *t = theme_cur();
    float kw = key_cap_width(key);
    if (is_shoulder_key(key)) {
        float py = y - ICON_SHLD_H * 0.5f;
        const unsigned char *glyph = key[0] == 'L' ? ICON_SHLD_L : ICON_SHLD_R;
        Texture **gtex = key[0] == 'L' ? &s_shld_l_tex : &s_shld_r_tex;
        if (t->ink) {
            draw_icon_wh(ICON_SHLD_PLATE, ICON_SHLD_W, ICON_SHLD_H, &s_shld_plate_tex, x, py + 1.0f,
                         with_alpha(t->ink->shadow, 0.92f * a));
            draw_icon_wh(ICON_SHLD_PLATE, ICON_SHLD_W, ICON_SHLD_H, &s_shld_plate_tex, x, py,
                         with_alpha(t->ink->panel_hi, 0.96f * a));
            draw_icon_wh(glyph, ICON_SHLD_W, ICON_SHLD_H, gtex, x, py, with_alpha(t->ink->fg_hi, a));
        } else {
            draw_icon_wh(ICON_SHLD_PLATE, ICON_SHLD_W, ICON_SHLD_H, &s_shld_plate_tex, x, py,
                         with_alpha(LIGHT, 0.94f * a));
            draw_icon_wh(glyph, ICON_SHLD_W, ICON_SHLD_H, gtex, x, py, with_alpha(DARK, a));
        }
        return kw;
    }
    if (t->ink) {
        gfx_round_rect(x, y - 7.0f, kw, 14.0f, 3.0f, with_alpha(t->ink->shadow, 0.92f * a));
        gfx_round_rect(x + 1.0f, y - 6.0f, kw - 2.0f, 12.0f, 2.2f, with_alpha(t->ink->panel_hi, 0.96f * a));
        text_draw(x + kw / 2.0f, y + 3.5f, 0.42f, 1, with_alpha(t->ink->fg_hi, a), ALIGN_CENTER, key);
    } else {
        gfx_round_rect(x, y - 7.0f, kw, 14.0f, 3.0f, with_alpha(LIGHT, 0.94f * a));
        text_draw(x + kw / 2.0f, y + 3.5f, 0.42f, 1, with_alpha(DARK, a), ALIGN_CENTER, key);
    }
    return kw;
}

float ui_draw_key_cap(float x, float y, const char *key, float alpha)
{
    return key_cap(x, y, key, alpha);
}

static const char *hints_lr_label(const Ui *ui)
{
    if (ui && ui->tab == TAB_PICTURES && ui->pic_folder >= 0)
        return L(S_TAB_PICTURES);
    return L(S_HINT_TAB);
}

static float hints_width_for(const Ui *ui, float tab_size)
{
    float lw = key_cap_width("L"), rw = key_cap_width("R");
    return lw + 2.0f + rw + 6.0f + text_width(tab_size, 0, hints_lr_label(ui));
}

static const char *hints_confirm_label(const Ui *ui)
{
    if (ui->tab == TAB_MEDIA)
        return L(S_F_OPEN);
    int cnt = view(ui)->count;
    if (ui->tab == TAB_LIBRARY && cnt > 0)
        return L(S_F_OPEN);
    if ((ui->tab == TAB_GAMES || ui->tab == TAB_APPS) && cnt > 0 && !ui->moving)
        return (row_has_library_card(ui->tab, cnt) && ui->sel[ui->tab] == cnt) ? L(S_F_OPEN) : L(S_LAUNCH);
    return NULL;
}

static const char *hints_triangle_label(const Ui *ui)
{
    int has_tri = ui->tab == TAB_GAMES || ui->tab == TAB_APPS || ui->tab == TAB_LIBRARY || ui->tab == TAB_MEDIA;
    if (!has_tri || (ui->moving && (ui->tab == TAB_GAMES || ui->tab == TAB_APPS)))
        return NULL;
    if (g_btn_triangle == 0)
        return L(S_SEARCH);
    if (g_btn_triangle == 1)
        return L(S_SETTINGS);
    return NULL;
}

static const char *hints_select_label(const Ui *ui)
{
    if (ui->moving)
        return NULL;
    if (g_btn_select == 0 && (ui->tab == TAB_GAMES || ui->tab == TAB_LIBRARY))
        return L(S_CATEGORIES);
    if (g_btn_select == 1 && (ui->tab == TAB_GAMES || ui->tab == TAB_APPS || ui->tab == TAB_LIBRARY || ui->tab == TAB_MEDIA))
        return L(S_TAB_MUSIC);
    return NULL;
}

static float hints_total_width(const Ui *ui)
{
    const char *tri = hints_triangle_label(ui);
    const char *sel = hints_select_label(ui);
    const char *conf = hints_confirm_label(ui);
    float base = hints_width_for(ui, 0.56f);
    float sw = tri ? 29.0f + text_width(0.56f, 0, tri) : 0.0f;
    float cw = conf ? 29.0f + text_width(0.56f, 0, conf) : 0.0f;
    float catw = sel ? 12.0f + key_cap_width("SELECT") + 5.0f + text_width(0.56f, 0, sel) : 0.0f;
    return base + sw + catw + cw;
}

static void draw_hints(Ui *ui)
{
    const Theme *t = theme_cur();
    float a = ui->intro * (ui->launch < 0 ? 1 : 1 - smooth(ui->launch * 2));
    const char *tab = hints_lr_label(ui);
    const char *tri = hints_triangle_label(ui);
    const char *sel = hints_select_label(ui);
    const char *conf = hints_confirm_label(ui);
    const float tab_sz = 0.56f;
    float w = hints_total_width(ui);
    float x = SCREEN_W - LIB_MARGIN - w, y = 257.0f;

    u32 label_col = t->ink ? COLOR_ALPHA(t->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a));
    x += key_cap(x, y, "L", a) + 2.0f;
    x += key_cap(x, y, "R", a) + 6.0f;
    text_draw(x, y + 4.5f, tab_sz, 0, label_col, ALIGN_LEFT, tab);
    if (tri) {
        x += text_width(tab_sz, 0, tab) + 12.0f;
        theme_button(t, x + 6.5f, y, 6.5f, BTN_TRIANGLE, 0,
                     with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        text_draw(x + 17.0f, y + 4.5f, 0.56f, 0, label_col, ALIGN_LEFT, tri);
        x += 17.0f + text_width(0.56f, 0, tri);
    } else if (conf || sel) {
        x += text_width(tab_sz, 0, tab);
    }
    if (sel) {
        x += 12.0f;
        x += key_cap(x, y, "SELECT", a) + 5.0f;
        text_draw(x, y + 4.5f, 0.56f, 0, label_col, ALIGN_LEFT, sel);
        x += text_width(0.56f, 0, sel);
    }
    if (conf) {
        x += 12.0f;
        theme_button(t, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 0,
                     with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        text_draw(x + 17.0f, y + 4.5f, 0.56f, 0, label_col, ALIGN_LEFT, conf);
    }
}

static void draw_library_tile(Ui *ui, int list_index, float x, float y, float w, float h,
                              float focus, float card_a, float title_a, float art_a)
{
    const Theme *t = theme_cur();
    u32 fglow = (focus > 0.01f && !(t->ink && t->ink->no_glow)) ? theme_toggle_on(t) : 0;
    draw_card(ui, list_index, x, y, w, h, focus, card_a, art_a, fglow);
    IconSlot *slot = loader_icon(list_index);
    float shown = slot && slot->state == SLOT_READY && slot->tex ? slot->shown : 0.0f;
    if (shown <= 0.02f || title_a <= 0.02f)
        return;

    float s = w / CELL_W;
    float r = 4.5f * s;
    float ta = title_a * shown;
    draw_card_scrim(x, y, w, h, r, 16.0f * s, (int)(205 * ta));
    float tsz = 0.36f * s;
    float max_tw = w - 10.0f * s;
    typedef struct { int idx; float max_w; const EntryList *list; int count; u32 gen; char label[48]; } LibTileCache;
    static LibTileCache cache[32];
    LibTileCache *tc = &cache[list_index & 31];
    if (tc->idx != list_index || tc->list != ui->list || tc->count != ui->list->count ||
        tc->gen != s_list_gen || fabsf(tc->max_w - max_tw) > 0.5f) {
        text_ellipsis_bold(tc->label, sizeof(tc->label), ui->list->items[list_index].title, tsz, 1, max_tw);
        tc->idx = list_index;
        tc->list = ui->list;
        tc->count = ui->list->count;
        tc->gen = s_list_gen;
        tc->max_w = max_tw;
    }
    text_draw(x + 5.5f * s, y + h - 5.5f * s, tsz, 1,
              with_alpha(THEME_INK(t, text_inverse, TEXT_MAIN), ta), ALIGN_LEFT, tc->label);
}

/* Biblioteket: allt i ett rutnät, rubrik med antal och sortering, vald titel nere till vänster. */
static void draw_library(Ui *ui)
{
    const LoaderView *v = view(ui);
    const Theme *t = theme_cur();
    float art_a = ui_art_alpha(ui);
    float launch = ui->launch < 0 || ui->launch_from_popup ? 0 : smooth(ui->launch);
    float a = ui->intro * smooth(ui->tab_anim);
    float ui_a = a * (1 - smooth(launch * 2));
    float slide = (1 - smooth(ui->tab_anim)) * 10;

    /* Rensa sorteringskapsel uppe till höger för att lämna plats till kategori-knappen till vänster. */
    char sort_txt[64];
    snprintf(sort_txt, sizeof(sort_txt), "%s: %s", L(S_SORT), L(ui->lib_sort ? S_SORT_RECENT : S_SORT_NAME));
    float sw_txt = text_width(0.50f, 0, sort_txt);
    float sort_w = 8.0f + 11.0f + 5.0f + sw_txt + 10.0f;
    float sort_x = SCREEN_W - LIB_MARGIN - sort_w, sort_y = 35.5f;
    u32 sort_border = t->ink       ? COLOR_ALPHA(t->ink->border, (int)(235 * ui_a))
                    : g_theme == 0 ? RGBA(62, 74, 94, (int)(200 * ui_a))
                                   : COLOR_ALPHA(t->accent, (int)(135 * ui_a));
    u32 sort_fill = t->ink         ? COLOR_ALPHA(t->ink->panel, (int)(242 * ui_a))
                  : g_theme == 0   ? RGBA(23, 30, 42, (int)(240 * ui_a))
                                   : COLOR_ALPHA(t->card, (int)(235 * ui_a));
    u32 sort_fg = t->ink ? COLOR_ALPHA(t->ink->text, (int)(245 * ui_a)) : RGBA(203, 213, 225, (int)(242 * ui_a));
    gfx_round_rect(sort_x, sort_y, sort_w, 20.0f, 10.0f, sort_border);
    gfx_round_rect(sort_x + 1.0f, sort_y + 1.0f, sort_w - 2.0f, 18.0f, 9.0f, sort_fill);
    theme_button(t, sort_x + 13.5f, sort_y + 10.0f, 5.5f, BTN_SQUARE, 0,
                 with_alpha(LIGHT, 0.96f * ui_a), with_alpha(DARK, ui_a));
    text_draw(sort_x + 24.0f, sort_y + 13.5f, 0.50f, 0, sort_fg, ALIGN_LEFT, sort_txt);

    /* Rubrik + antal-kapsel till vänster. */
    char head[96];
    const char *raw_head = ui->cat[TAB_LIBRARY] ? cat_title(ui->cat[TAB_LIBRARY]) : L(S_LIB_ALL);
    float max_head_w = sort_x - LIB_MARGIN - 52.0f;
    text_ellipsis_bold(head, sizeof(head), raw_head, 0.66f, 1, max_head_w > 60.0f ? max_head_w : 60.0f);
    float hw = text_width(0.66f, 1, head);
    u32 head_col = ink_over_art(t, t->ink ? t->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    text_draw(LIB_MARGIN, 49.0f, 0.66f, 1, with_alpha(head_col, ui_a), ALIGN_LEFT, head);
    char num[16];
    snprintf(num, sizeof(num), "%d", v->count);
    float nw = text_width(0.48f, 1, num);
    float pw = nw + 14.0f;
    if (pw < 20.0f)
        pw = 20.0f;
    float cx = LIB_MARGIN + hw + 8.0f;
    u32 count_bg = t->ink       ? COLOR_ALPHA(t->ink->panel, (int)(240 * ui_a))
                 : g_theme == 0 ? RGBA(34, 45, 64, (int)(225 * ui_a))
                                : COLOR_ALPHA(t->card, (int)(235 * ui_a));
    u32 count_fg = t->ink ? COLOR_ALPHA(t->ink->text, (int)(245 * ui_a)) : RGBA(168, 182, 204, (int)(245 * ui_a));
    gfx_round_rect(cx, 37.5f, pw, 16.0f, 8.0f, count_bg);
    text_draw(cx + pw / 2.0f, 48.5f, 0.48f, 1, count_fg, ALIGN_CENTER, num);

    /* Korten – vertikalt balanserade vid få objekt och skrollbara vid fler än 2 rader. */
    int sel = ui->sel[TAB_LIBRARY];
    float focus_anim = smooth(ui->label_anim);
    float grid_y0 = v->count <= GRID_COLS * 2 ? GRID_Y + 14.0f : GRID_Y;
    int first_row = (int)floorf(ui->grid_scroll) - 1, last_row = (int)ceilf(ui->grid_scroll) + GRID_ROWS + 1;
    gfx_clip(0, GRID_Y - 8, SCREEN_W, GRID_BOTTOM - (GRID_Y - 8));
    float sx = 0, sy = 0, sw = 0, shh = 0;
    for (int p = first_row * GRID_COLS; p < (last_row + 1) * GRID_COLS && p < v->count; p++) {
        if (p < 0)
            continue;
        int r = p / GRID_COLS, c = p % GRID_COLS;
        float x = LIB_MARGIN + c * (CELL_W + GRID_GAP);
        float y = grid_y0 + (r - ui->grid_scroll) * ROW_STEP + slide;
        if (y > SCREEN_H || y + CELL_H < GRID_Y - 8)
            continue;
        if (p == sel) { /* ritas sist, ovanpå grannarna */
            sx = x; sy = y; sw = CELL_W; shh = CELL_H;
            continue;
        }
        float fade = clampf((GRID_BOTTOM - y) / CELL_H, 0, 1) * clampf((y + CELL_H - GRID_Y + 8) / CELL_H, 0, 1);
        float ta = a * (1 - launch) * fade;
        draw_library_tile(ui, v->idx[p], x, y, CELL_W, CELL_H, 0, ta, ta, art_a);
    }
    if (sw > 0) {
        float grow = 1 + 0.08f * focus_anim;
        float w = sw * grow, h = shh * grow;
        float cx_tile = sx + sw / 2, cy_tile = sy + shh / 2;
        if (launch > 0) { /* startanimation: kortet växer mot mitten */
            gfx_clip_reset();
            float g = 1 + launch * 2.4f;
            w *= g;
            h *= g;
            cx_tile = lerpf(cx_tile, SCREEN_W / 2, launch);
            cy_tile = lerpf(cy_tile, SCREEN_H / 2, launch);
        }
        draw_library_tile(ui, v->idx[sel], cx_tile - w / 2, cy_tile - h / 2, w, h,
                          0.4f + 0.6f * focus_anim, a, a * (1 - launch), art_a);
    }
    gfx_clip_reset();
    {
        int total_rows = (v->count + GRID_COLS - 1) / GRID_COLS;
        ui_draw_scrollbar(SCREEN_W - 8.0f, GRID_Y, GRID_BOTTOM - GRID_Y - 6.0f,
                          ui->grid_scroll, (float)GRID_ROWS, (float)total_rows, ui_a);
    }

    /* Vald titel med typetikett nere till vänster, synkad med footerns högerkant. */
    int i = ui_selected(ui);
    if (i >= 0) {
        static float max_w_cached;
        float bw = draw_meta_badge(LIB_MARGIN, 251.0f, type_name(ui->list->items[i].type), ui_a);
        float tx = LIB_MARGIN + bw + 8.0f;
        float max_w = SCREEN_W - LIB_MARGIN - hints_total_width(ui) - 14.0f - tx;
        if (max_w < 40.0f)
            max_w = 40.0f;
        if (ui->lib_label_for != i || fabsf(max_w_cached - max_w) > 1.0f) {
            text_ellipsis(ui->lib_label, sizeof(ui->lib_label), ui->list->items[i].title, 0.58f, max_w);
            ui->lib_label_for = i;
            max_w_cached = max_w;
        }
        text_draw(tx + (1 - focus_anim) * 6.0f, 260.5f, 0.58f, 0,
                  with_alpha(THEME_INK(t, text, TEXT_MAIN), ui_a * focus_anim), ALIGN_LEFT, ui->lib_label);
    }
}

/* Musikfliken: låtlista till vänster, "spelas nu" med förlopp till höger, knapptips nere till vänster */
typedef struct { int idx; char title[100]; char sub[72]; } RowCache;

static void draw_play_glyph(float cx, float cy, float r, int paused, u32 color)
{
    if (paused) {
        gfx_rect(cx - r * 0.55f, cy - r * 0.6f, r * 0.38f, r * 1.2f, color);
        gfx_rect(cx + r * 0.17f, cy - r * 0.6f, r * 0.38f, r * 1.2f, color);
    } else {
        float xy[6] = { cx - r * 0.42f, cy - r * 0.62f, cx + r * 0.68f, cy, cx - r * 0.42f, cy + r * 0.62f };
        gfx_fan(cx, cy, xy, 3, color);
    }
}

/* Spolning: två trianglar åt hållet man spolar (▶▶ eller ◀◀) */
static void draw_seek_glyph(float cx, float cy, float r, int dir, u32 color)
{
    for (int k = 0; k < 2; k++) {
        float tip = cx + dir * (k ? r : 0), back = tip - dir * r;
        float xy[6] = { back, cy - r * 0.7f, tip, cy, back, cy + r * 0.7f };
        gfx_fan((back + tip) / 2, cy, xy, 3, color);
    }
}

/* Tipstexterna säger ms0:/ – på PSP Go:s internminne visas ef0:/ i stället */
static const char *on_root(const char *s)
{
    static char buf[160];
    const char *p = strstr(s, "ms0:");
    if (!p || !strcmp(g_root, "ms0:"))
        return s;
    snprintf(buf, sizeof(buf), "%.*s%s%s", (int)(p - s), s, g_root, p + 4);
    return buf;
}

/* Blanda-symbolen: två korsade pilar, ca 18×12 px runt (cx, cy) */
static void draw_shuffle(float cx, float cy, u32 c)
{
    u32 cc[2] = { c, c };
    float l1[4] = { cx - 9, cy + 5, cx + 5, cy - 5 }, l2[4] = { cx - 9, cy - 5, cx + 5, cy + 5 };
    gfx_stroke(l1, cc, 2, 2);
    gfx_stroke(l2, cc, 2, 2);
    float up[6] = { cx + 9, cy - 5, cx + 4, cy - 8.5f, cx + 4, cy - 1.5f };
    float dn[6] = { cx + 9, cy + 5, cx + 4, cy + 1.5f, cx + 4, cy + 8.5f };
    gfx_fan(cx + 5.7f, cy - 5, up, 3, c);
    gfx_fan(cx + 5.7f, cy + 5, dn, 3, c);
}

static void draw_folder_glyph(float cx, float cy, float size, u32 color)
{
    float w = size, h = size * 0.78f;
    float x = cx - w * 0.5f, y = cy - h * 0.5f;
    float r = fmaxf(1.2f, size * 0.12f);
    gfx_round_rect(x, y, w * 0.44f, h * 0.34f, r * 0.75f, color);
    gfx_round_rect(x, y + h * 0.18f, w, h * 0.82f, r, color);
}

static void draw_artist_glyph(float cx, float cy, float size, u32 color)
{
    gfx_circle(cx, cy - size * 0.20f, size * 0.22f, color);
    float sw = size * 0.72f, sh = size * 0.34f;
    gfx_round_rect(cx - sw * 0.5f, cy + size * 0.08f, sw, sh, sh * 0.45f, color);
}

static void draw_music_marquee(float x, float y, float size, int bold, u32 color, float max_w,
                               const char *full, int reset_key, float dt,
                               float cx, float cy, float cw, float ch)
{
    float tw = text_width(size, bold, full);
    if (tw <= max_w) {
        text_draw(x, y, size, bold, color, ALIGN_LEFT, full);
        return;
    }
    if (g_reduce_motion) {
        char shown[128];
        text_ellipsis_bold(shown, sizeof(shown), full, size, bold, max_w);
        text_draw(x, y, size, bold, color, ALIGN_LEFT, shown);
        return;
    }
    static int s_key = -99999;
    static float s_t = 0.0f;
    if (s_key != reset_key) {
        s_key = reset_key;
        s_t = 0.0f;
    }
    s_t += dt;
    float overflow = tw - max_w;
    float pause = 0.85f, speed = 26.0f, span = overflow / speed, fade_t = 0.22f;
    float period = fade_t + pause + span + pause + fade_t;
    if (s_t >= period)
        s_t = fmodf(s_t, period);
    float phase = s_t, mfade = 1.0f, off = 0.0f;
    if (phase < fade_t) {
        mfade = phase / fade_t;
    } else if (phase < fade_t + pause) {
        off = 0.0f;
    } else if (phase < fade_t + pause + span) {
        off = (phase - fade_t - pause) * speed;
    } else if (phase < fade_t + pause + span + pause) {
        off = overflow;
    } else {
        off = overflow;
        mfade = 1.0f - (phase - (fade_t + pause + span + pause)) / fade_t;
    }

    float ix0 = fmaxf(x, cx), iy0 = fmaxf(y - 12.0f, cy);
    float ix1 = fminf(x + max_w, cx + cw), iy1 = fminf(y + 5.0f, cy + ch);
    if (ix1 > ix0 && iy1 > iy0) {
        gfx_clip(ix0, iy0, ix1 - ix0, iy1 - iy0);
        text_draw(x - off, y, size, bold, with_alpha(color, mfade), ALIGN_LEFT, full);
        gfx_clip(cx, cy, cw, ch);
    }
}

/* Radrendering för spårlistan i musikfliken (med miniatyromslag) */
static void draw_music_row(float x, float y, float w, const char *title, const char *full_title, const char *sub,
                           Texture *cover, float cover_fade, int row_key, int selected, int active, int playing,
                           float time, float dt, float a, float art_a, float cx, float cy, float cw, float ch)
{
    const Theme *t = theme_cur();
    float rh = MTRACK_ROW_H - 2.0f;
    if (selected)
        theme_sel_box(t, x, y, w, rh, 7.0f, with_alpha(LIGHT, 0.95f * a));
    u32 main = selected ? with_alpha(THEME_INK(t, sel_ink, DARK), a)
                        : with_alpha(ink_over_art(t, t->ink ? t->ink->text : TEXT_MAIN, TEXT_MAIN, art_a), a);
    u32 dim = selected ? (t->ink ? with_alpha(t->ink->text_dim, a) : RGBA(74, 82, 96, (int)(255 * a)))
                       : ink_over_art(t, COLOR_ALPHA(t->ink ? t->ink->text_dim : TEXT_DIM, (int)(245 * a)),
                                      RGBA(134, 146, 166, (int)(240 * a)), art_a);
    u32 tile = active
        ? (t->ink ? with_alpha(t->ink->pill_fill, a)
                  : (g_theme == 0 ? RGBA(232, 62, 62, (int)(255 * a)) : with_alpha(t->accent, a)))
        : (t->ink ? COLOR_ALPHA(t->ink->panel_alt, (int)(245 * a))
                  : (selected ? RGBA(44, 52, 68, (int)(235 * a)) : RGBA(31, 38, 50, (int)(238 * a))));
    u32 note = active ? with_alpha(THEME_INK(t, pill_ink, LIGHT), a)
        : (t->ink ? with_alpha(selected ? t->ink->fg_hi : t->ink->text_dim, a)
                  : (selected ? with_alpha(LIGHT, 0.90f * a) : RGBA(154, 166, 186, (int)(225 * a))));
    float ts = 22.0f;
    float tx = x + 6.0f, ty = y + (rh - ts) * 0.5f;
    gfx_round_rect(tx, ty, ts, ts, 4.5f, tile);
    draw_note(tx + ts * 0.5f, ty + ts * 0.5f, 11.0f, note);
    if (cover) {
        float ca = smooth(cover_fade);
        gfx_tex(cover, tx, ty, ts, ts, RGBA(255, 255, 255, (int)(255 * a * ca)));
        if (active) {
            u32 ring = t->ink ? with_alpha(t->ink->pill_fill, a)
                              : (g_theme == 0 ? RGBA(232, 62, 62, (int)(255 * a)) : with_alpha(t->accent, a));
            gfx_ring(tx - 0.5f, ty - 0.5f, ts + 1.0f, ts + 1.0f, 5.0f, ring);
        }
    }
    if (active) {
        float ex = x + w - 20.0f;
        for (int k = 0; k < 3; k++) {
            float hgt = playing ? 3.5f + 7.5f * (0.5f + 0.5f * sinf(time * (7.0f + k * 2.3f) + k)) : 3.5f;
            gfx_rect(ex + k * 4.0f, y + rh - 6.5f - hgt, 2.5f, hgt, main);
        }
    }
    float text_x = x + 34.0f;
    float max_tw = w - (active ? 59.0f : 45.0f);
    if (selected && full_title)
        draw_music_marquee(text_x, y + 12.0f, 0.58f, 0, main, max_tw, full_title, row_key, dt, cx, cy, cw, ch);
    else
        text_draw(text_x, y + 12.0f, 0.58f, 0, main, ALIGN_LEFT, title);
    text_draw(text_x, y + 22.5f, 0.45f, 0, dim, ALIGN_LEFT, sub);
}

static void draw_transport_step(float cx, float cy, int dir, int active, float a)
{
    const Theme *t = theme_cur();
    u32 bg = active ? (t->ink ? with_alpha(t->ink->pill_fill, a) : with_alpha(t->accent, 0.88f * a))
                    : (t->ink ? COLOR_ALPHA(t->ink->panel_alt, (int)(242 * a)) : RGBA(37, 45, 58, (int)(238 * a)));
    u32 fg = t->ink ? (active ? with_alpha(t->ink->pill_ink, a) : with_alpha(t->ink->fg_hi, a))
                    : with_alpha(LIGHT, 0.94f * a);
    gfx_round_rect(cx - 12.0f, cy - 9.0f, 24.0f, 18.0f, 4.0f, bg);
    draw_seek_glyph(cx, cy, 4.2f, dir, fg);
}

static u32 hash_str_color(const char *s, u32 salt)
{
    u32 h = 2166136261u ^ salt;
    for (; *s; s++)
        h = (h ^ (u8)*s) * 16777619u;
    return h;
}

static void draw_music_header(Ui *ui, int vcount, float a, float slide, float art_a)
{
    const Theme *th = theme_cur();
    float hy = MUSIC_LIST_Y + slide;
    float right_x = MUSIC_LIST_X + MUSIC_LIST_W;

    /* Right pill: SELECT mode toggle in grid, or pos/total counter in track list */
    char pill_txt[48];
    float pill_w;
    if (ui->music_view) {
        const char *other = L(music_group_label((ui->music_group + 1) % MUSIC_GRP_COUNT));
        text_ellipsis(pill_txt, sizeof(pill_txt), other, 0.45f, 76.0f);
        float kw = key_cap_width("SELECT");
        pill_w = 6.0f + kw + 4.0f + text_width(0.45f, 0, pill_txt) + 7.0f;
    } else {
        snprintf(pill_txt, sizeof(pill_txt), "%d/%d", vcount > 0 ? ui->music_sel + 1 : 0, vcount);
        pill_w = text_width(0.45f, 0, pill_txt) + 12.0f;
    }
    float pill_x = right_x - pill_w;
    u32 p_border = th->ink      ? COLOR_ALPHA(th->ink->border, (int)(230 * a))
                 : g_theme == 0 ? RGBA(62, 74, 94, (int)(200 * a))
                                : COLOR_ALPHA(th->accent, (int)(135 * a));
    u32 p_fill = th->ink        ? COLOR_ALPHA(th->ink->panel, (int)(242 * a))
               : g_theme == 0   ? RGBA(23, 30, 42, (int)(240 * a))
                                : COLOR_ALPHA(th->card, (int)(235 * a));
    u32 p_fg = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(203, 213, 225, (int)(242 * a));
    gfx_round_rect(pill_x, hy, pill_w, 18.0f, 9.0f, p_border);
    gfx_round_rect(pill_x + 1.0f, hy + 1.0f, pill_w - 2.0f, 16.0f, 8.0f, p_fill);
    if (ui->music_view) {
        float kx = pill_x + 5.0f;
        kx += key_cap(kx, hy + 9.0f, "SELECT", a) + 4.0f;
        text_draw(kx, hy + 12.5f, 0.45f, 0, p_fg, ALIGN_LEFT, pill_txt);
    } else {
        text_draw(pill_x + pill_w * 0.5f, hy + 12.5f, 0.45f, 0, p_fg, ALIGN_CENTER, pill_txt);
    }

    /* Left heading + count badge */
    const char *raw_head;
    int badge_num;
    if (ui->music_view) {
        if (music_is_artist_mode(ui->music_group) && ui->music_artist >= 1 && ui->music_artist <= s_ngrp) {
            raw_head = s_groups[ui->music_artist - 1].title;
            badge_num = s_nart_alb;
        } else {
            raw_head = L(music_group_label(ui->music_group));
            badge_num = s_ngrp;
        }
    } else if (music_is_artist_mode(ui->music_group)) {
        if (ui->music_artist >= 1 && ui->music_artist <= s_ngrp) {
            if (ui->music_album >= 1 && ui->music_album <= s_nart_alb)
                raw_head = s_art_albums[ui->music_album - 1].title;
            else
                raw_head = s_groups[ui->music_artist - 1].title;
        } else {
            raw_head = L(S_ALL_TRACKS);
        }
        badge_num = vcount;
    } else if (ui->music_album >= 1 && ui->music_album <= s_ngrp) {
        raw_head = s_groups[ui->music_album - 1].title;
        badge_num = vcount;
    } else {
        raw_head = L(S_ALL_TRACKS);
        badge_num = vcount;
    }
    char num[16];
    snprintf(num, sizeof(num), "%d", badge_num);
    float nw = text_width(0.45f, 1, num);
    float bw = nw + 12.0f;
    if (bw < 18.0f)
        bw = 18.0f;
    float max_hw = pill_x - MUSIC_LIST_X - bw - 12.0f;
    if (max_hw < 40.0f)
        max_hw = 40.0f;
    char head[64];
    text_ellipsis_bold(head, sizeof(head), raw_head, 0.58f, 1, max_hw);
    float hw = text_width(0.58f, 1, head);
    u32 head_col = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    text_draw(MUSIC_LIST_X, hy + 13.0f, 0.58f, 1, with_alpha(head_col, a), ALIGN_LEFT, head);

    float bx = MUSIC_LIST_X + hw + 6.0f;
    u32 count_bg = th->ink      ? COLOR_ALPHA(th->ink->panel, (int)(240 * a))
                 : g_theme == 0 ? RGBA(34, 45, 64, (int)(225 * a))
                                : COLOR_ALPHA(th->card, (int)(235 * a));
    u32 count_fg = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(168, 182, 204, (int)(245 * a));
    gfx_round_rect(bx, hy + 1.5f, bw, 15.0f, 7.5f, count_bg);
    text_draw(bx + bw * 0.5f, hy + 12.0f, 0.45f, 1, count_fg, ALIGN_CENTER, num);
}

static void draw_music_grid_tile(Ui *ui, int idx, const char *key, const char *raw_title, const char *raw_sub,
                                 int rep_track, int is_all, int placeholder_kind,
                                 float x, float y, float s, int selected,
                                 int playing_here, int playing, float dt, float a, float art_a,
                                 float cx, float cy, float cw, float ch)
{
    const Theme *th = theme_cur();
    float grow = selected ? 1.06f : 1.0f;
    float ts = s * grow;
    float tx = x - (ts - s) * 0.5f;
    float ty = y - (ts - s) * 0.5f;
    float rad = 8.0f * grow;

    if (selected && !(th->ink && th->ink->no_glow))
        gfx_glow(tx, ty + 2.0f, ts, ts, 6.0f, with_alpha(theme_toggle_on(th), 0.35f * a));
    else
        gfx_glow(tx, ty + 2.0f, ts, ts, 4.0f, RGBA(0, 0, 0, (int)(75 * a)));

    if (is_all) {
        u32 bg0 = th->ink ? COLOR_ALPHA(th->ink->panel_alt, (int)(245 * a))
                          : with_alpha(mix(th->card, th->accent, 0.28f), 0.94f * a);
        gfx_round_rect(tx, ty, ts, ts, rad, bg0);
        gfx_gradient_v(tx + 2.0f, ty + ts * 0.45f, ts - 4.0f, ts * 0.55f - 2.0f,
                       RGBA(0, 0, 0, 0), RGBA(0, 0, 0, (int)(70 * a)));
        u32 ic = th->ink ? with_alpha(th->ink->fg_hi, a) : RGBA(240, 244, 250, (int)(235 * a));
        draw_note(tx + ts * 0.5f, ty + ts * 0.48f, ts * 0.38f, ic);
    } else {
        unsigned h = hash_str_color(key ? key : "", (unsigned)(idx + 1) * 2654435761u);
        int r0 = 56 + (h >> 8) % 120, g0 = 58 + (h >> 16) % 110, b0 = 86 + (h >> 24) % 140;
        gfx_round_rect(tx, ty, ts, ts, rad, RGBA(r0, g0, b0, (int)(255 * a)));
        gfx_gradient_v(tx + 2.0f, ty + ts * 0.45f, ts - 4.0f, ts * 0.55f - 2.0f,
                       RGBA(0, 0, 0, 0), RGBA(0, 0, 0, (int)(75 * a)));
        u32 ph_col = RGBA(255, 255, 255, (int)(225 * a));
        if (placeholder_kind == 1)
            draw_folder_glyph(tx + ts * 0.5f, ty + ts * 0.5f, ts * 0.40f, ph_col);
        else if (placeholder_kind == 2)
            draw_artist_glyph(tx + ts * 0.5f, ty + ts * 0.5f, ts * 0.42f, ph_col);
        else
            draw_note(tx + ts * 0.5f, ty + ts * 0.5f, ts * 0.36f, ph_col);

        float cov_a = 0.0f;
        Texture *cov = loader_cover_get(rep_track, s_grp_gen, ui->music_cover_stamp, dt, &cov_a);
        if (cov)
            gfx_tex(cov, tx, ty, ts, ts, RGBA(255, 255, 255, (int)(255 * a * smooth(cov_a))));

        if (placeholder_kind == 1 && cov) {
            float bx = tx + 4.0f, by = ty + 4.0f;
            gfx_round_rect(bx, by, 14.0f, 11.0f, 3.0f, RGBA(12, 16, 24, (int)(175 * a)));
            draw_folder_glyph(bx + 7.0f, by + 5.5f, 8.5f, RGBA(242, 244, 248, (int)(235 * a)));
        }
    }

    if (playing_here) {
        u32 pill_bg = th->ink ? with_alpha(th->ink->pill_fill, a)
                              : (g_theme == 0 ? RGBA(232, 62, 62, (int)(245 * a)) : with_alpha(th->accent, 0.95f * a));
        u32 pill_fg = with_alpha(THEME_INK(th, pill_ink, LIGHT), a);
        float px = tx + ts - 16.0f, py = ty + ts - 14.0f;
        gfx_round_rect(px, py, 13.0f, 11.0f, 3.0f, pill_bg);
        for (int k = 0; k < 3; k++) {
            float hgt = playing ? 2.5f + 4.5f * (0.5f + 0.5f * sinf(ui->time * (7.0f + k * 2.3f) + k)) : 3.0f;
            gfx_rect(px + 2.5f + k * 3.0f, py + 9.0f - hgt, 1.8f, hgt, pill_fg);
        }
    }

    if (selected) {
        u32 sel_col = th->ink ? with_alpha(th->ink->sel_edge, a) : with_alpha(LIGHT, 0.96f * a);
        gfx_ring(tx - 1.5f, ty - 1.5f, ts + 3.0f, ts + 3.0f, rad + 1.5f, sel_col);
    }

    /* Title & subtitle directly beneath the cover */
    float max_lw = s + 6.0f;
    float lx = x - 3.0f;
    u32 tcol = selected ? with_alpha(THEME_INK(th, text, TEXT_MAIN), a)
                        : with_alpha(ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a), 0.92f * a);
    u32 scol = ink_over_art(th, COLOR_ALPHA(th->ink ? th->ink->text_dim : TEXT_DIM, (int)(235 * a)),
                            RGBA(146, 158, 178, (int)(230 * a)), art_a);
    float label_y = ty + ts + 10.5f;
    if (selected) {
        draw_music_marquee(lx, label_y, 0.43f, 1, tcol, max_lw, raw_title,
                           10000 + ui->music_group * 100000 + ui->music_artist * 400 + idx, dt, cx, cy, cw, ch);
    } else {
        char tbuf[48];
        text_ellipsis(tbuf, sizeof(tbuf), raw_title, 0.42f, max_lw);
        text_draw(lx, label_y, 0.42f, 0, tcol, ALIGN_LEFT, tbuf);
    }
    char sbuf[48];
    text_ellipsis(sbuf, sizeof(sbuf), raw_sub, 0.35f, max_lw);
    text_draw(lx, label_y + 9.5f, 0.35f, 0, scol, ALIGN_LEFT, sbuf);
}

static void draw_music_grid_item(Ui *ui, int k, int artist_lvl0, int artist_lvl1,
                                 float x, float y, int selected, int cur, int state,
                                 float dt, float a, float art_a, float cx, float cy, float cw, float ch)
{
    int playing = state == MUSIC_PLAYING;
    if (artist_lvl0) {
        const MusicGroup *mg = &s_groups[k];
        int playing_here = cur >= 0 && cur < MAX_MUSIC_TRACKS && state != MUSIC_STOPPED && s_track_grp[cur] == k + 1;
        draw_music_grid_tile(ui, k, mg->key, mg->title, mg->sub, mg->rep_track, 0, 2,
                             x, y, MGRID_TILE, selected, playing_here, playing, dt, a, art_a, cx, cy, cw, ch);
    } else if (artist_lvl1) {
        const ArtistAlbum *alb = &s_art_albums[k];
        int playing_here = cur >= 0 && cur < MAX_MUSIC_TRACKS && state != MUSIC_STOPPED && s_art_track_alb[cur] == k + 1;
        draw_music_grid_tile(ui, k, alb->key, alb->title, alb->sub, alb->rep_track, 0, 0,
                             x, y, MGRID_TILE, selected, playing_here, playing, dt, a, art_a, cx, cy, cw, ch);
    } else if (k == 0) {
        char all_sub[48];
        snprintf(all_sub, sizeof(all_sub), "%d %s", s_grp_count, L(S_TRACKS));
        draw_music_grid_tile(ui, 0, "", L(S_ALL_TRACKS), all_sub, -1, 1, 0,
                             x, y, MGRID_TILE, selected, 0, playing, dt, a, art_a, cx, cy, cw, ch);
    } else {
        const MusicGroup *mg = &s_groups[k - 1];
        int playing_here = cur >= 0 && cur < MAX_MUSIC_TRACKS && state != MUSIC_STOPPED && s_track_grp[cur] == k;
        draw_music_grid_tile(ui, k, mg->key, mg->title, mg->sub, mg->rep_track, 0,
                             ui->music_group == MUSIC_GRP_FOLDERS ? 1 : 0,
                             x, y, MGRID_TILE, selected, playing_here, playing, dt, a, art_a, cx, cy, cw, ch);
    }
}

static void draw_music_grid(Ui *ui, float dt, float a, float slide, float art_a)
{
    int artist_mode = music_is_artist_mode(ui->music_group);
    int artist_lvl0 = artist_mode && ui->music_artist == 0;
    int artist_lvl1 = artist_mode && ui->music_artist >= 1;
    int total = artist_lvl0 ? s_ngrp : (artist_lvl1 ? s_nart_alb : s_ngrp + 1);
    int gsel = artist_lvl0 ? ui->artist_sel : ui->album_sel;
    float gscroll = artist_lvl0 ? ui->artist_scroll : ui->album_scroll;
    int cur = music_current(), state = music_state();
    float cx = 0.0f, cy = MGRID_Y - 6.0f + slide, cw = MUSIC_PANEL_X - 6.0f, ch = 186.0f;
    gfx_clip(cx, cy, cw, ch);

    int first_row = (int)floorf(gscroll) - 1;
    int last_row = (int)ceilf(gscroll) + MGRID_VIS_ROWS;
    if (first_row < 0)
        first_row = 0;

    /* Prefetch one row ahead/behind for smooth scrolling */
    for (int r = first_row; r <= last_row + 1; r++) {
        for (int c = 0; c < MGRID_COLS; c++) {
            int k = r * MGRID_COLS + c;
            if (k < 0 || k >= total)
                continue;
            int rep = -1;
            if (artist_lvl0)
                rep = s_groups[k].rep_track;
            else if (artist_lvl1)
                rep = s_art_albums[k].rep_track;
            else if (k >= 1)
                rep = s_groups[k - 1].rep_track;
            if (rep >= 0)
                loader_cover_get(rep, s_grp_gen, ui->music_cover_stamp, 0.0f, NULL);
        }
    }

    float sel_x = 0.0f, sel_y = 0.0f;
    int has_sel = 0;
    for (int r = first_row; r <= last_row; r++) {
        for (int c = 0; c < MGRID_COLS; c++) {
            int k = r * MGRID_COLS + c;
            if (k >= total)
                break;
            float x = MGRID_X + c * (MGRID_TILE + MGRID_GAP_X);
            float y = MGRID_Y + (r - gscroll) * MGRID_ROW_H + slide;
            if (y > cy + ch || y + MGRID_ROW_H < cy)
                continue;
            if (k == gsel) {
                sel_x = x;
                sel_y = y;
                has_sel = 1;
                continue;
            }
            float fade = clampf((cy + ch - y) / 20.0f, 0.0f, 1.0f) * clampf((y + MGRID_ROW_H - cy) / 20.0f, 0.0f, 1.0f);
            draw_music_grid_item(ui, k, artist_lvl0, artist_lvl1, x, y, 0, cur, state,
                                 dt, a * fade, art_a, cx, cy, cw, ch);
        }
    }
    if (has_sel) {
        draw_music_grid_item(ui, gsel, artist_lvl0, artist_lvl1, sel_x, sel_y, !ui->music_panel_focus, cur, state,
                             dt, a, art_a, cx, cy, cw, ch);
    }
    gfx_clip_reset();
    {
        int grid_rows = (total + MGRID_COLS - 1) / MGRID_COLS;
        ui_draw_scrollbar(MUSIC_PANEL_X - 7.0f, MGRID_Y, ch - 8.0f,
                          gscroll, (float)MGRID_VIS_ROWS, (float)grid_rows, a);
    }
}

static void draw_music(Ui *ui)
{
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float a = ui->intro * smooth(ui->tab_anim);
    float slide = (1 - smooth(ui->tab_anim)) * 10;
    int n = music_count(), cur = music_current(), state = music_state();

    static float s_prev_time = 0.0f;
    float dt = clampf(ui->time - s_prev_time, 0.0f, 0.05f);
    s_prev_time = ui->time;
    ui->music_cover_stamp++;

    /* --- höger kort: "spelas nu" --- */
    float px = MUSIC_PANEL_X, pw = SCREEN_W - LIB_MARGIN - MUSIC_PANEL_X;
    float py = MUSIC_LIST_Y + slide, ph = MUSIC_PANEL_H;
    u32 border = ui->music_panel_focus ? (th->ink ? with_alpha(th->ink->sel_edge, a) : with_alpha(LIGHT, 0.92f * a))
               : th->ink      ? COLOR_ALPHA(th->ink->border, (int)(235 * a))
               : g_theme == 0 ? RGBA(44, 55, 74, (int)(210 * a))
                              : with_alpha(th->accent, 0.35f * a);
    u32 panel_bg = th->ink      ? COLOR_ALPHA(th->ink->panel, (int)(242 * a))
                 : g_theme == 0 ? RGBA(18, 24, 34, (int)(238 * a))
                                : with_alpha(th->card, 0.90f * a);
    if (ui->music_panel_focus && !(th->ink && th->ink->no_glow))
        gfx_glow(px, py + 2.0f, pw, ph, 6.0f, with_alpha(theme_toggle_on(th), 0.28f * a));
    gfx_round_rect(px, py, pw, ph, 10.0f, border);
    gfx_round_rect(px + 1.0f, py + 1.0f, pw - 2.0f, ph - 2.0f, 9.2f, panel_bg);
    if (ui->music_panel_focus)
        gfx_ring(px - 0.5f, py - 0.5f, pw + 1.0f, ph + 1.0f, 10.5f, border);
    text_draw(px + 12.0f, py + 16.5f, 0.54f, 0, with_alpha(THEME_INK(th, text, TEXT_MAIN), a), ALIGN_LEFT, L(S_NOW_PLAYING));
    u32 shuf_col = th->ink ? (th->ink->switch_on ? th->ink->ok : th->ink->sym[THEME_SYM_CROSS]) : th->accent;
    u32 shuf_on = with_alpha(shuf_col, a);
    u32 shuf_off = th->ink ? COLOR_ALPHA(th->ink->text_muted, (int)(160 * a)) : RGBA(140, 152, 172, (int)(75 * a));
    draw_shuffle(px + pw - 20.0f, py + 12.5f, g_shuffle ? shuf_on : shuf_off);
    gfx_rect(px + 10.0f, py + 25.0f, pw - 20.0f, 1.0f,
             th->ink      ? COLOR_ALPHA(th->ink->border, (int)(200 * a))
           : g_theme == 0 ? RGBA(44, 55, 74, (int)(190 * a))
                          : RGBA(255, 255, 255, (int)(28 * a)));

    const Track *t = cur >= 0 ? music_track(cur) : NULL;
    float as = 72.0f, ax = px + (pw - as) * 0.5f, ay = py + 33.0f;
    unsigned h = (cur >= 0 ? (unsigned)cur : 7u) * 2654435761u;
    int r0 = 60 + (h >> 8) % 120, g0 = 60 + (h >> 16) % 110, b0 = 90 + (h >> 24) % 140;
    gfx_glow(ax, ay + 3.0f, as, as, 8.0f, RGBA(0, 0, 0, (int)(110 * a)));
    u32 art_bg = t ? RGBA(r0, g0, b0, (int)(255 * a))
                   : (th->ink ? COLOR_ALPHA(th->ink->panel_alt, (int)(235 * a)) : RGBA(30, 38, 52, (int)(205 * a)));
    gfx_round_rect(ax, ay, as, as, 8.0f, art_bg);
    if (t)
        gfx_gradient_v(ax + 4.0f, ay + as * 0.5f, as - 8.0f, as * 0.5f - 4.0f,
                       RGBA(0, 0, 0, 0), RGBA(0, 0, 0, (int)(65 * a)));
    u32 note_empty = (!t && th->ink) ? COLOR_ALPHA(th->ink->text_muted, (int)(185 * a))
                                     : RGBA(255, 255, 255, (int)((t ? 230 : 105) * a));
    draw_note(ax + as * 0.5f, ay + as * 0.5f, 30.0f, note_empty);
    if (ui->cover && ui->cover_for == cur && cur >= 0) {
        float ca = smooth(ui->cover_fade);
        gfx_tex(ui->cover, ax, ay, as, as, RGBA(255, 255, 255, (int)(255 * a * ca)));
    }

    static char ptitle[100], partist[72];
    static int pfor = -2, pgen = -1;
    static const char *plang;
    if (pfor != cur || pgen != music_generation() || plang != L(S_UNKNOWN_ARTIST)) {
        pgen = music_generation();
        plang = L(S_UNKNOWN_ARTIST);
        text_ellipsis(ptitle, sizeof(ptitle), t ? t->title : L(S_NOTHING_PLAYING), 0.58f, pw - 20.0f);
        text_ellipsis(partist, sizeof(partist), t ? (t->artist[0] ? t->artist : L(S_UNKNOWN_ARTIST)) : "", 0.46f, pw - 20.0f);
        pfor = cur;
    }
    text_draw(px + pw * 0.5f, ay + as + 16.0f, 0.58f, 0, with_alpha(THEME_INK(th, text, TEXT_MAIN), a), ALIGN_CENTER, ptitle);
    u32 sub_col = th->ink ? COLOR_ALPHA(th->ink->text_dim, (int)(245 * a)) : RGBA(148, 163, 184, (int)(235 * a));
    text_draw(px + pw * 0.5f, ay + as + 30.0f, 0.46f, 0, sub_col, ALIGN_CENTER, partist);

    if (t) {
        int seek = ui->seeking || ui->seek_show > 0;
        float el = seek ? ui->seek_pos : music_elapsed(), du = music_duration();
        float bw = pw - 28.0f, bxx = px + 14.0f, by = py + ph - 53.0f;
        gfx_round_rect(bxx, by, bw, 3.0f, 1.5f,
                       th->ink ? COLOR_ALPHA(th->ink->panel_deep, (int)(240 * a)) : RGBA(44, 56, 74, (int)(220 * a)));
        if (du > 0) {
            float fw = fmaxf(3.0f, bw * clampf(el / du, 0.0f, 1.0f));
            u32 bar_fg = THEME_INK(th, fg_hi, LIGHT);
            gfx_round_rect(bxx, by, fw, 3.0f, 1.5f, with_alpha(bar_fg, 0.96f * a));
            gfx_circle(bxx + fw, by + 1.5f, ui->seeking ? 4.2f : 2.8f, with_alpha(bar_fg, a));
        }
        char e[12], d[12];
        format_time(e, sizeof(e), el);
        format_time(d, sizeof(d), du);
        u32 ts_col = th->ink ? COLOR_ALPHA(th->ink->text_dim, (int)(240 * a)) : RGBA(140, 152, 172, (int)(235 * a));
        text_draw(bxx, by + 13.0f, 0.44f, 0, ts_col, ALIGN_LEFT, e);
        if (du > 0)
            text_draw(bxx + bw, by + 13.0f, 0.44f, 0, ts_col, ALIGN_RIGHT, d);
        float tx = px + pw * 0.5f, ty = py + ph - 21.0f;
        int prev_hi = (ui->seeking && ui->seek_dir < 0) || (ui->music_step_dir < 0 && ui->music_step_time > 0.0f);
        int next_hi = (ui->seeking && ui->seek_dir > 0) || (ui->music_step_dir > 0 && ui->music_step_time > 0.0f);
        draw_transport_step(tx - 34.0f, ty, -1, prev_hi, a);
        if (ui->music_panel_focus)
            gfx_ring(tx - 13.0f, ty - 13.0f, 26.0f, 26.0f, 13.0f, with_alpha(theme_toggle_on(th), 0.95f * a));
        gfx_circle(tx, ty, 10.5f, with_alpha(THEME_INK(th, pill_fill, LIGHT), 0.96f * a));
        u32 glyph_fg = THEME_INK(th, pill_ink, DARK);
        if (ui->seeking)
            draw_seek_glyph(tx, ty, 5.2f, ui->seek_dir, with_alpha(glyph_fg, a));
        else
            draw_play_glyph(tx, ty, 6.2f, state == MUSIC_PLAYING, with_alpha(glyph_fg, a));
        draw_transport_step(tx + 34.0f, ty, 1, next_hi, a);
    } else if (n && ui->music_panel_focus) {
        float tx = px + pw * 0.5f, ty = py + ph - 21.0f;
        gfx_ring(tx - 13.0f, ty - 13.0f, 26.0f, 26.0f, 13.0f, with_alpha(theme_toggle_on(th), 0.95f * a));
        gfx_circle(tx, ty, 10.5f, with_alpha(THEME_INK(th, pill_fill, LIGHT), 0.96f * a));
        draw_play_glyph(tx, ty, 6.2f, 0, with_alpha(THEME_INK(th, pill_ink, DARK), a));
    }

    float left_max = MUSIC_PANEL_X - LIB_MARGIN - 16.0f;
    int anniv_bg = !g_wallpaper[0] && th->ink && (th->deco == DECO_ANNIV || th->deco == DECO_ANNIV_DARK);
    if (anniv_bg) {
        float lx = 8.0f, lw = MUSIC_PANEL_X - 16.0f;
        float ly = n ? MUSIC_LIST_Y + slide : 86.0f, lh = n ? MUSIC_PANEL_H : 72.0f;
        gfx_round_rect(lx, ly, lw, lh, 10.0f, COLOR_ALPHA(th->ink->border, (int)(220 * a)));
        gfx_round_rect(lx + 1.0f, ly + 1.0f, lw - 2.0f, lh - 2.0f, 9.2f, COLOR_ALPHA(th->ink->panel, (int)(222 * a)));
    }
    u32 list_main = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 list_dim = ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);
    if (!n && music_scanning()) {
        float tsz = text_fit(0.85f, 0.55f, 0, left_max, L(S_LOADING_MUSIC));
        text_draw(LIB_MARGIN, 112.0f, tsz, 0, with_alpha(list_main, a), ALIGN_LEFT, L(S_LOADING_MUSIC));
        for (int i = 0; i < 3; i++) { /* tre punkter som pulserar i tur och ordning */
            float p = 0.5f + 0.5f * sinf(ui->time * 6.0f - i * 0.9f);
            gfx_circle(LIB_MARGIN + 4 + i * 12, 134.0f, 2 + p, COLOR_ALPHA(th->accent, (int)((90 + 165 * p) * a)));
        }
        return;
    }
    if (!n) {
        const char *hint = on_root(L(S_HINT_MUSIC));
        float tsz = text_fit(0.85f, 0.55f, 0, left_max, L(S_NO_MUSIC));
        float hsz = text_fit(0.56f, 0.38f, 0, left_max, hint);
        text_draw(LIB_MARGIN, 112.0f, tsz, 0, with_alpha(list_main, a), ALIGN_LEFT, L(S_NO_MUSIC));
        text_draw(LIB_MARGIN, 134.0f, hsz, 0, with_alpha(list_dim, a), ALIGN_LEFT, hint);
        return;
    }

    /* --- vänster sida: rubrik + rutnät (album/mappar) eller spårlista med omslag --- */
    int vcount = music_view_count(ui);
    draw_music_header(ui, vcount, a, slide, art_a);

    if (ui->music_view) {
        draw_music_grid(ui, dt, a, slide, art_a);
    } else {
        static RowCache cache[MTRACK_ROWS + 3];
        static int cache_gen = -1, cache_cur = -2, cache_stopped = -1, cache_grp = -1, cache_art = -1, cache_mode = -1;
        static const char *cache_lang;
        int stopped = state == MUSIC_STOPPED;
        if (cache_gen != music_generation() || cache_lang != L(S_UNKNOWN_ARTIST)
            || cache_cur != cur || cache_stopped != stopped
            || cache_grp != ui->music_album || cache_art != ui->music_artist || cache_mode != ui->music_group) {
            for (int i = 0; i < MTRACK_ROWS + 3; i++)
                cache[i].idx = -1;
            cache_gen = music_generation();
            cache_lang = L(S_UNKNOWN_ARTIST);
            cache_cur = cur;
            cache_stopped = stopped;
            cache_grp = ui->music_album;
            cache_art = ui->music_artist;
            cache_mode = ui->music_group;
        }
        float cx = 0.0f, cy = MTRACK_Y - 2.0f + slide, cw = MUSIC_PANEL_X - 8.0f, ch = MTRACK_ROWS * MTRACK_ROW_H + 2.0f;
        gfx_clip(cx, cy, cw, ch);
        int first = (int)floorf(ui->music_scroll), last = first + MTRACK_ROWS;
        int pre_lo = first - 3 < 0 ? 0 : first - 3;
        int pre_hi = last + 3 >= vcount ? vcount - 1 : last + 3;
        for (int i = pre_lo; i <= pre_hi; i++) {
            int tidx = music_view_track(ui, i);
            if (tidx >= 0)
                loader_cover_get(tidx, s_grp_gen, ui->music_cover_stamp, 0.0f, NULL);
        }
        for (int i = first < 0 ? 0 : first; i <= last && i < vcount; i++) {
            int tidx = music_view_track(ui, i);
            const Track *tr = tidx >= 0 ? music_track(tidx) : NULL;
            if (!tr)
                continue;
            float y = MTRACK_Y + (i - ui->music_scroll) * MTRACK_ROW_H + slide;
            RowCache *c = &cache[i % (MTRACK_ROWS + 3)];
            int active = tidx == cur && state != MUSIC_STOPPED;
            if (c->idx != i) {
                float max_tw = MUSIC_LIST_W - (active ? 59.0f : 45.0f);
                text_ellipsis(c->title, sizeof(c->title), tr->title, 0.58f, max_tw);
                text_ellipsis(c->sub, sizeof(c->sub), tr->artist[0] ? tr->artist : L(S_UNKNOWN_ARTIST), 0.45f, max_tw);
                c->idx = i;
            }
            float cov_a = 0.0f;
            Texture *cov = loader_cover_get(tidx, s_grp_gen, ui->music_cover_stamp, dt, &cov_a);
            draw_music_row(MUSIC_LIST_X, y, MUSIC_LIST_W, c->title, tr->title, c->sub,
                           cov, cov_a, tidx, !ui->music_panel_focus && i == ui->music_sel, active, state == MUSIC_PLAYING,
                           ui->time, dt, a, art_a, cx, cy, cw, ch);
        }
        gfx_clip_reset();
        ui_draw_scrollbar(MUSIC_PANEL_X - 7.0f, MTRACK_Y, MTRACK_ROWS * MTRACK_ROW_H - 4.0f,
                          ui->music_scroll, (float)MTRACK_ROWS, (float)vcount, a);
    }

    /* knapptips nere till vänster i fotraden */
    float x = LIB_MARGIN, y = 257.0f;
    u32 label_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a));
    u32 active_lbl = th->ink ? with_alpha(th->ink->sym[THEME_SYM_CROSS], a) : with_alpha(th->accent, a);
    int cur_tidx = !ui->music_view ? music_view_track(ui, ui->music_sel) : -1;
    const char *play = ui->music_panel_focus ? L(state == MUSIC_PLAYING ? S_PAUSE : S_PLAY)
                     : L(ui->music_view ? S_SELECT : cur_tidx == cur && state == MUSIC_PLAYING ? S_PAUSE : S_PLAY);
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 0,
                 with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    x += 17.0f;
    text_draw(x, y + 4.5f, 0.54f, 0, label_col, ALIGN_LEFT, play);
    x += text_width(0.54f, 0, play) + 10.0f;
    theme_button(th, x + 6.5f, y, 6.5f, BTN_SQUARE, 0, with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    x += 17.0f;
    text_draw(x, y + 4.5f, 0.54f, 0, g_shuffle ? active_lbl : label_col, ALIGN_LEFT, L(S_SHUFFLE));
    x += text_width(0.54f, 0, L(S_SHUFFLE)) + 10.0f;
    if (ui->music_panel_focus) {
        theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 0,
                     with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        x += 17.0f;
        text_draw(x, y + 4.5f, 0.54f, 0, label_col, ALIGN_LEFT, L(S_BACK));
        x += text_width(0.54f, 0, L(S_BACK)) + 10.0f;
    } else {
        theme_button(th, x + 6.5f, y, 6.5f, BTN_TRIANGLE, 0, with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        x += 17.0f;
        const char *tri_lbl = ui->music_view
            ? L(S_TRACKS)
            : (music_is_artist_mode(ui->music_group) && ui->music_artist >= 1
                   ? L(S_ALBUMS)
                   : L(music_group_label(ui->music_group)));
        text_draw(x, y + 4.5f, 0.54f, 0, label_col, ALIGN_LEFT, tri_lbl);
        x += text_width(0.54f, 0, tri_lbl) + 10.0f;
    }
    if (ui->music_panel_focus || !ui->music_view) {
        u32 arr = THEME_INK(th, fg_hi, LIGHT);
        float l[6] = { x, y, x + 6.0f, y - 4.5f, x + 6.0f, y + 4.5f };
        gfx_fan(x + 3.0f, y, l, 3, with_alpha(arr, 0.94f * a));
        float r[6] = { x + 15.0f, y, x + 9.0f, y - 4.5f, x + 9.0f, y + 4.5f };
        gfx_fan(x + 12.0f, y, r, 3, with_alpha(arr, 0.94f * a));
        float max_tw = SCREEN_W - LIB_MARGIN - hints_total_width(ui) - 14.0f - (x + 19.0f);
        float tsize = text_fit(0.54f, 0.38f, 0, max_tw, L(S_TRACK));
        text_draw(x + 19.0f, y + 4.5f, tsize, 0, label_col, ALIGN_LEFT, L(S_TRACK));
    }
}

/* Bildfliken: mappkort (nivå 0) eller bildlista + förhandsvisning i vald mapp (nivå 1), helskärm med ✕ */
static void draw_pic_folder_tile(const Ui *ui, int idx, const PicFolder *f,
                                 float x, float y, int selected, float dt, float a, float art_a,
                                 float cx, float cy, float cw, float ch)
{
    const Theme *th = theme_cur();
    float grow = selected ? 1.05f : 1.0f;
    float tw = PGRID_CARD_W * grow;
    float th_c = PGRID_CARD_H * grow;
    float tx = x - (tw - PGRID_CARD_W) * 0.5f;
    float ty = y - (th_c - PGRID_CARD_H) * 0.5f;
    float rad = 8.0f * grow;

    if (selected && !(th->ink && th->ink->no_glow))
        gfx_glow(tx, ty + 2.0f, tw, th_c, 6.0f, with_alpha(theme_toggle_on(th), 0.35f * a));
    else
        gfx_glow(tx, ty + 2.0f, tw, th_c, 4.0f, RGBA(0, 0, 0, (int)(75 * a)));

    unsigned h = hash_str_color(f->dir_path, (unsigned)(idx + 1) * 2654435761u);
    int r0 = 52 + (h >> 8) % 110, g0 = 58 + (h >> 16) % 110, b0 = 86 + (h >> 24) % 135;
    gfx_round_rect(tx, ty, tw, th_c, rad, RGBA(r0, g0, b0, (int)(255 * a)));
    gfx_gradient_v(tx + 2.0f, ty + th_c * 0.42f, tw - 4.0f, th_c * 0.58f - 2.0f,
                   RGBA(0, 0, 0, 0), RGBA(0, 0, 0, (int)(85 * a)));
    draw_folder_glyph(tx + tw * 0.5f, ty + th_c * 0.50f, th_c * 0.46f, RGBA(255, 255, 255, (int)(230 * a)));

    /* True total count badge on top-left when folder had zero paths stored past the cap */
    if (f->total_count > 0 && f->count == 0) {
        char ctag[16];
        snprintf(ctag, sizeof(ctag), "%d", f->total_count);
        float ctag_w = fmaxf(16.0f, text_width(0.38f, 1, ctag) + 8.0f);
        float bx = tx + 5.0f, by = ty + 5.0f;
        gfx_round_rect(bx, by, ctag_w, 12.0f, 4.0f, RGBA(12, 16, 24, (int)(185 * a)));
        text_draw(bx + ctag_w * 0.5f, by + 9.0f, 0.38f, 1, RGBA(242, 244, 248, (int)(240 * a)), ALIGN_CENTER, ctag);
    }

    /* Storage tag pill when the same folder name exists on both ms0: and ef0: */
    if (f->dup_name) {
        const char *tag = f->storage == PIC_DEV_EF0 ? "ef0:" : "ms0:";
        float tag_w = text_width(0.38f, 1, tag) + 8.0f;
        float bx = tx + tw - tag_w - 5.0f, by = ty + 5.0f;
        gfx_round_rect(bx, by, tag_w, 12.0f, 4.0f, RGBA(12, 16, 24, (int)(185 * a)));
        text_draw(bx + tag_w * 0.5f, by + 9.0f, 0.38f, 1, RGBA(242, 244, 248, (int)(240 * a)), ALIGN_CENTER, tag);
    }

    if (selected) {
        u32 sel_col = th->ink ? with_alpha(th->ink->sel_edge, a) : with_alpha(LIGHT, 0.96f * a);
        gfx_ring(tx - 1.5f, ty - 1.5f, tw + 3.0f, th_c + 3.0f, rad + 1.5f, sel_col);
    }

    float max_lw = PGRID_CARD_W + 4.0f;
    float lx = x - 2.0f;
    u32 tcol = selected ? with_alpha(THEME_INK(th, text, TEXT_MAIN), a)
                        : with_alpha(ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a), 0.92f * a);
    u32 scol = ink_over_art(th, COLOR_ALPHA(th->ink ? th->ink->text_dim : TEXT_DIM, (int)(235 * a)),
                            RGBA(146, 158, 178, (int)(230 * a)), art_a);
    float label_y = ty + th_c + 10.5f;
    if (selected) {
        draw_music_marquee(lx, label_y, 0.45f, 1, tcol, max_lw, f->name,
                           500000 + idx, dt, cx, cy, cw, ch);
    } else {
        char tbuf[64];
        text_ellipsis(tbuf, sizeof(tbuf), f->name, 0.44f, max_lw);
        text_draw(lx, label_y, 0.44f, 0, tcol, ALIGN_LEFT, tbuf);
    }
    char sub[64], sbuf[64];
    if (f->total_count > 0 && f->count == 0)
        snprintf(sub, sizeof(sub), "%s", L(S_PIC_NOT_LOADED));
    else if (f->count < f->total_count)
        snprintf(sub, sizeof(sub), L(S_PIC_COUNT_OF), f->count, f->total_count);
    else
        snprintf(sub, sizeof(sub), L(S_F_ITEMS), f->total_count);
    text_ellipsis(sbuf, sizeof(sbuf), sub, 0.37f, max_lw);
    text_draw(lx, label_y + 9.5f, 0.37f, 0, scol, ALIGN_LEFT, sbuf);
    (void)ui;
}

static void draw_pic_folders(Ui *ui, float a, float slide, float art_a)
{
    const Theme *th = theme_cur();
    u32 main_fg = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 dim_fg = ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);
    int total = s_npic_folders;

    if (!total && media_loading()) {
        text_draw(MARGIN, 120, 0.9f, 0, with_alpha(main_fg, a), ALIGN_LEFT, L(S_LOADING_MEDIA));
        return;
    }
    if (!total) {
        text_draw(MARGIN, 120, 0.9f, 0, with_alpha(main_fg, a), ALIGN_LEFT, L(S_NO_PICTURES));
        text_draw(MARGIN, 142, 0.62f, 0, with_alpha(dim_fg, a), ALIGN_LEFT, on_root(L(S_HINT_PICTURES)));
        return;
    }

    static float last_time = -1.0f;
    float dt = last_time >= 0.0f ? clampf(ui->time - last_time, 0.0f, 0.1f) : 0.016f;
    last_time = ui->time;

    /* Header: Pictures + folder count pill */
    {
        u32 hcol = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : with_alpha(main_fg, a);
        text_draw(LIB_MARGIN, 46.0f + slide, 0.58f, 1, with_alpha(main_fg, a), ALIGN_LEFT, L(S_TAB_PICTURES));
        char cnt[16];
        snprintf(cnt, sizeof(cnt), "%d", total);
        float hw = text_width(0.58f, 1, L(S_TAB_PICTURES));
        float cw = fmaxf(18.0f, text_width(0.45f, 1, cnt) + 12.0f);
        u32 cbg = th->ink ? COLOR_ALPHA(th->ink->panel, (int)(240 * a)) : COLOR_ALPHA(th->card, (int)(235 * a));
        gfx_round_rect(LIB_MARGIN + hw + 6.0f, 34.5f + slide, cw, 15.0f, 7.5f, cbg);
        text_draw(LIB_MARGIN + hw + 6.0f + cw * 0.5f, 45.0f + slide, 0.45f, 1, hcol, ALIGN_CENTER, cnt);
    }

    float cx = 0.0f, cy = PGRID_Y - 6.0f + slide, cw = SCREEN_W - 12.0f, ch = 186.0f;
    gfx_clip(cx, cy, cw, ch);
    int first_row = (int)floorf(ui->pic_folder_scroll) - 1;
    int last_row = (int)ceilf(ui->pic_folder_scroll) + PGRID_VIS_ROWS;
    if (first_row < 0)
        first_row = 0;

    float sel_x = 0.0f, sel_y = 0.0f;
    int has_sel = 0;
    for (int r = first_row; r <= last_row; r++) {
        for (int c = 0; c < PGRID_COLS; c++) {
            int k = r * PGRID_COLS + c;
            if (k >= total)
                break;
            float x = PGRID_X + c * (PGRID_CARD_W + PGRID_GAP_X);
            float y = PGRID_Y + (r - ui->pic_folder_scroll) * PGRID_ROW_H + slide;
            if (y > cy + ch || y + PGRID_ROW_H < cy)
                continue;
            if (k == ui->pic_folder_sel) {
                sel_x = x;
                sel_y = y;
                has_sel = 1;
                continue;
            }
            float fade = clampf((cy + ch - y) / 20.0f, 0.0f, 1.0f) * clampf((y + PGRID_ROW_H - cy) / 20.0f, 0.0f, 1.0f);
            draw_pic_folder_tile(ui, k, &s_pic_folders[k], x, y, 0, dt, a * fade, art_a, cx, cy, cw, ch);
        }
    }
    if (has_sel)
        draw_pic_folder_tile(ui, ui->pic_folder_sel, &s_pic_folders[ui->pic_folder_sel],
                             sel_x, sel_y, 1, dt, a, art_a, cx, cy, cw, ch);
    gfx_clip_reset();

    int grid_rows = (total + PGRID_COLS - 1) / PGRID_COLS;
    if (grid_rows > PGRID_VIS_ROWS)
        ui_draw_scrollbar(SCREEN_W - 10.0f, PGRID_Y, ch - 8.0f,
                          ui->pic_folder_scroll, (float)PGRID_VIS_ROWS, (float)grid_rows, a);

    /* Footer hints: ✕ Open  ○ Back */
    float x = LIB_MARGIN, y = 257.0f;
    u32 foot_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a));
    const char *open = L(S_F_OPEN), *back = L(S_BACK);
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 0,
                 with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    x += 17.0f;
    text_draw(x, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, open);
    x += text_width(0.54f, 0, open) + 12.0f;
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 0,
                 with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    text_draw(x + 17.0f, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, back);
}

static void draw_pictures(Ui *ui)
{
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float a = ui->intro * smooth(ui->tab_anim);
    float slide = (1 - smooth(ui->tab_anim)) * 10;

    if (ui->pic_folder < 0 || ui->pic_folder >= s_npic_folders) {
        draw_pic_folders(ui, a, slide, art_a);
        return;
    }

    const PicFolder *folder = &s_pic_folders[ui->pic_folder];
    int n = folder->count;
    int abs_sel = n > 0 ? folder->first + ui->pic_sel : -1;

    u32 main_fg = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 dim_fg = ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);
    u32 cap_col = THEME_INK(th, text_dim, TEXT_DIM);

    /* Folder with images on disk that were not stored because the 500-path cap was reached */
    if (n <= 0) {
        u32 hcol = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : with_alpha(main_fg, a);
        char cnt[32];
        snprintf(cnt, sizeof(cnt), "%d", folder->total_count);
        float cw = fmaxf(18.0f, text_width(0.45f, 1, cnt) + 12.0f);
        char raw_hdr[96], hdr[96];
        if (folder->dup_name)
            snprintf(raw_hdr, sizeof(raw_hdr), "%s (%s)", folder->name,
                     folder->storage == PIC_DEV_EF0 ? "ef0:" : "ms0:");
        else
            snprintf(raw_hdr, sizeof(raw_hdr), "%s", folder->name);
        text_ellipsis_bold(hdr, sizeof(hdr), raw_hdr, 0.58f, 1, SCREEN_W - 2 * LIB_MARGIN - cw - 8.0f);
        text_draw(LIB_MARGIN, 46.0f + slide, 0.58f, 1, with_alpha(main_fg, a), ALIGN_LEFT, hdr);
        float hw = text_width(0.58f, 1, hdr);
        u32 cbg = th->ink ? COLOR_ALPHA(th->ink->panel, (int)(240 * a)) : COLOR_ALPHA(th->card, (int)(235 * a));
        gfx_round_rect(LIB_MARGIN + hw + 6.0f, 34.5f + slide, cw, 15.0f, 7.5f, cbg);
        text_draw(LIB_MARGIN + hw + 6.0f + cw * 0.5f, 45.0f + slide, 0.45f, 1, hcol, ALIGN_CENTER, cnt);

        const char *msg = folder->total_count > 0 ? L(S_PIC_NOT_LOADED) : L(S_NO_PICTURES);
        text_draw(MARGIN, 120.0f + slide, 0.85f, 0, with_alpha(main_fg, a), ALIGN_LEFT, msg);
        if (folder->total_count > 0) {
            char sub[48];
            snprintf(sub, sizeof(sub), L(S_PIC_COUNT_OF), 0, folder->total_count);
            text_draw(MARGIN, 142.0f + slide, 0.60f, 0, with_alpha(dim_fg, a), ALIGN_LEFT, sub);
        }

        float x = LIB_MARGIN, y = 257.0f;
        u32 foot_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a));
        theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 0,
                     with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        text_draw(x + 17.0f, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, L(S_BACK));
        return;
    }

    /* --- förhandsvisning till höger --- */
    float px = PANEL_X, pw = SCREEN_W - LIB_MARGIN - PANEL_X, py = MLIST_Y + slide, ph = MROWS * MROW_H - 2;
    if (th->ink) {
        gfx_round_rect(px, py, pw, ph, 10, COLOR_ALPHA(th->ink->border, (int)(235 * a)));
        gfx_round_rect(px + 1, py + 1, pw - 2, ph - 2, 9.2f, COLOR_ALPHA(th->ink->panel, (int)(242 * a)));
    } else {
        gfx_round_rect(px, py, pw, ph, 10, RGBA(255, 255, 255, (int)(16 * a)));
    }
    float bx = px + 10, by = py + 10, bw = pw - 20, bh = ph - 44;
    gfx_round_rect(bx, by, bw, bh, 7, RGBA(18, 19, 24, (int)(200 * a)));

    if (!ui->cc_open && !ui->qs_open && !ui->cat_open)
        ui->pic_drawn = 1;

    Texture *active_tx = pic_active_tex(ui);
    if (n > 0 && active_tx && ui->pic_tex_for == abs_sel) {
        Texture *tx = active_tx;
        float pa = smooth(ui->pic_fade);
        float s = fminf(bw / tx->w, bh / tx->h);
        float iw = tx->w * s, ih = tx->h * s;
        float ix = bx + (bw - iw) / 2, iy = by + (bh - ih) / 2;
        gfx_glow(ix, iy + 2, iw, ih, 6, RGBA(0, 0, 0, (int)(120 * a * pa)));
        gfx_tex(tx, ix, iy, iw, ih, RGBA(255, 255, 255, (int)(255 * a * pa)));
        char info[128], cap[128];
        int rw = ui->pic_src_w > 0 ? ui->pic_src_w : tx->w;
        int rh = ui->pic_src_h > 0 ? ui->pic_src_h : tx->h;
        if (ui->pic_notice[0])
            snprintf(info, sizeof(info), "%s", ui->pic_notice);
        else
            snprintf(info, sizeof(info), "%d × %d  ·  %d / %d", rw, rh, ui->pic_sel + 1, n);
        text_ellipsis(cap, sizeof(cap), info, 0.48f, pw - 16.0f);
        text_draw(px + pw / 2, py + ph - 14, 0.48f, 0, with_alpha(cap_col, a), ALIGN_CENTER, cap);
    } else if (n > 0) {
        if (ui->pic_tex_for == abs_sel && !active_tx) {
            const char *msg = ui->pic_err[0] ? ui->pic_err : L(S_PIC_TOO_LARGE);
            char lines[4][96];
            int nl = text_wrap(msg, 0.48f, bw - 16.0f, lines, 4);
            float lh = 13.0f;
            float y0 = by + bh / 2 - (nl - 1) * lh * 0.5f;
            for (int li = 0; li < nl; li++)
                text_draw(bx + bw / 2, y0 + li * lh, 0.48f, 0, with_alpha(dim_fg, a), ALIGN_CENTER, lines[li]);
        }
        char info[48];
        if (ui->pic_tex_for == abs_sel && ui->pic_src_w > 0 && ui->pic_src_h > 0)
            snprintf(info, sizeof(info), "%d × %d  ·  %d / %d", ui->pic_src_w, ui->pic_src_h, ui->pic_sel + 1, n);
        else
            snprintf(info, sizeof(info), "%d / %d", ui->pic_sel + 1, n);
        text_draw(px + pw / 2, py + ph - 14, 0.48f, 0, with_alpha(cap_col, a), ALIGN_CENTER, info);
    }

    /* --- bildlistan till vänster: mappnamn + antal --- */
    float lw = PANEL_X - 14.0f - LIB_MARGIN;
    {
        u32 hcol = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : with_alpha(main_fg, a);
        char cnt[32];
        if (n < folder->total_count)
            snprintf(cnt, sizeof(cnt), L(S_PIC_COUNT_OF), n, folder->total_count);
        else
            snprintf(cnt, sizeof(cnt), "%d", folder->total_count);
        float cw = fmaxf(18.0f, text_width(0.45f, 1, cnt) + 12.0f);
        char raw_hdr[96], hdr[96];
        if (folder->dup_name)
            snprintf(raw_hdr, sizeof(raw_hdr), "%s (%s)", folder->name,
                     folder->storage == PIC_DEV_EF0 ? "ef0:" : "ms0:");
        else
            snprintf(raw_hdr, sizeof(raw_hdr), "%s", folder->name);
        text_ellipsis_bold(hdr, sizeof(hdr), raw_hdr, 0.58f, 1, lw - cw - 8.0f);
        text_draw(LIB_MARGIN, 46.0f + slide, 0.58f, 1, with_alpha(main_fg, a), ALIGN_LEFT, hdr);
        float hw = text_width(0.58f, 1, hdr);
        u32 cbg = th->ink ? COLOR_ALPHA(th->ink->panel, (int)(240 * a)) : COLOR_ALPHA(th->card, (int)(235 * a));
        gfx_round_rect(LIB_MARGIN + hw + 6.0f, 34.5f + slide, cw, 15.0f, 7.5f, cbg);
        text_draw(LIB_MARGIN + hw + 6.0f + cw * 0.5f, 45.0f + slide, 0.45f, 1, hcol, ALIGN_CENTER, cnt);
    }
    gfx_clip(0, MLIST_Y - 2, PANEL_X - 8, MROWS * MROW_H + 2);
    int first = (int)floorf(ui->pic_scroll), last = first + MROWS;
    for (int i = first; i <= last && i < n; i++) {
        if (i < 0)
            continue;
        const PicItem *it = &s_pics[folder->first + i];
        float y = MLIST_Y + (i - ui->pic_scroll) * MROW_H + slide;
        int selected = i == ui->pic_sel;
        if (selected)
            theme_sel_box(th, LIB_MARGIN - 4, y, lw + 8, MROW_H - 2, 7, with_alpha(LIGHT, 0.93f * a));
        u32 main = selected ? with_alpha(THEME_INK(th, sel_ink, DARK), a) : with_alpha(main_fg, a);
        u32 dim = selected ? (th->ink ? with_alpha(th->ink->text_dim, a) : RGBA(70, 72, 80, (int)(255 * a)))
                           : with_alpha(dim_fg, a);

        /* liten bildikon till vänster */
        int is_wall = g_wallpaper[0] && !strcmp(g_wallpaper, it->path);
        u32 ic = is_wall ? (th->ink ? with_alpha(th->ink->sym[THEME_SYM_CROSS], a) : with_alpha(th->accent, a)) : dim;
        gfx_round_rect(LIB_MARGIN + 2, y + 6.5f, 13, 10, 2, ic);
        u32 dot_col = selected ? with_alpha(THEME_INK(th, panel_hi, LIGHT), a)
                               : (th->ink ? with_alpha(th->ink->text_inverse, a) : RGBA(24, 25, 30, (int)(255 * a)));
        gfx_circle(LIB_MARGIN + 6, y + 10.0f, 1.3f, dot_col);

        char title[100], sub[72];
        text_ellipsis(title, sizeof(title), it->title, 0.58f, lw - 28);
        text_ellipsis(sub, sizeof(sub), it->sub, 0.44f, lw - 28);
        text_draw(LIB_MARGIN + 20, y + 10.5f, 0.58f, 0, main, ALIGN_LEFT, title);
        text_draw(LIB_MARGIN + 20, y + 20.5f, 0.44f, 0, dim, ALIGN_LEFT, sub);
    }
    gfx_clip_reset();
    ui_draw_scrollbar(PANEL_X - 7.0f, MLIST_Y, MROWS * MROW_H - 4.0f, ui->pic_scroll, (float)MROWS, (float)n, a);

    /* knapptips nere till vänster i fotlist: ✕ Öppna  □ Som bakgrundsbild  ○ Tillbaka */
    float x = LIB_MARGIN, y = 257.0f;
    u32 foot_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a));
    const char *open = L(S_F_OPEN), *wall = L(S_SET_WALLPAPER), *back = L(S_BACK);
    float max_x = SCREEN_W - LIB_MARGIN - hints_total_width(ui) - 10.0f;
    float back_w = 17.0f + text_width(0.54f, 0, back);
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 0,
                 with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    x += 17.0f;
    text_draw(x, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, open);
    x += text_width(0.54f, 0, open) + 10.0f;
    theme_button(th, x + 6.5f, y, 6.5f, BTN_SQUARE, 0, with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    x += 17.0f;
    float wall_avail = max_x - back_w - 10.0f - x;
    if (wall_avail > 36.0f) {
        float wsize = text_fit(0.54f, 0.40f, 0, wall_avail, wall);
        char wtxt[48];
        text_ellipsis(wtxt, sizeof(wtxt), wall, wsize, wall_avail);
        text_draw(x, y + 4.5f, wsize, 0, foot_col, ALIGN_LEFT, wtxt);
        x += text_width(wsize, 0, wtxt) + 10.0f;
    }
    if (x + back_w <= max_x + 4.0f) {
        theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 0,
                     with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        text_draw(x + 17.0f, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, back);
    }
}

static void draw_pic_fullscreen(Ui *ui)
{
    const Theme *th = theme_cur();
    int fcount = (ui->pic_folder >= 0 && ui->pic_folder < s_npic_folders) ? s_pic_folders[ui->pic_folder].count : 0;
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(8, 8, 12, 248));
    Texture *tx = pic_active_tex(ui);
    if (tx) {
        float s = fminf((float)SCREEN_W / tx->w, (float)SCREEN_H / tx->h);
        float w = tx->w * s, h = tx->h * s;
        gfx_tex(tx, (SCREEN_W - w) / 2, (SCREEN_H - h) / 2, w, h, RGBA(255, 255, 255, 255));
    }
    float ha = g_reduce_motion ? (ui->fs_hud > 0.0f ? 1.0f : 0.0f) : clampf(ui->fs_hud / 0.4f, 0.0f, 1.0f);
    if (ha <= 0.01f)
        return;
    /* liten knapprad längst ner: ○ Tillbaka  □ Som bakgrundsbild  L R  n / total */
    const char *back = L(S_BACK), *wall = L(S_SET_WALLPAPER);
    char cnt[32];
    snprintf(cnt, sizeof(cnt), "%d / %d", ui->pic_sel + 1, fcount > 0 ? fcount : 1);
    float lr_w = key_cap_width("L") + 2.0f + key_cap_width("R") + 6.0f;
    float w = 17 + text_width(0.52f, 0, back) + 14 + 17 + text_width(0.52f, 0, wall) + 14 + lr_w + text_width(0.52f, 0, cnt);
    float x = MARGIN, y = 248;
    gfx_round_rect(x - 8, y - 10, w + 16, 20, 10, RGBA(0, 0, 0, (int)(165 * ha)));
    u32 fg = with_alpha(THEME_INK(th, text_inverse, TEXT_MAIN), ha);
    u32 dim = with_alpha(th->ink ? th->ink->inv_dim : TEXT_DIM, ha);
    theme_button(th, x + 6, y, 6, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 1,
                 with_alpha(LIGHT, ha), with_alpha(DARK, ha));
    x += 16;
    text_draw(x, y + 4, 0.52f, 0, fg, ALIGN_LEFT, back);
    x += text_width(0.52f, 0, back) + 14;
    theme_button(th, x + 6, y, 6, BTN_SQUARE, 1, with_alpha(LIGHT, ha), with_alpha(DARK, ha));
    x += 16;
    text_draw(x, y + 4, 0.52f, 0, fg, ALIGN_LEFT, wall);
    x += text_width(0.52f, 0, wall) + 14;
    x += key_cap(x, y, "L", ha) + 2.0f;
    x += key_cap(x, y, "R", ha) + 6.0f;
    text_draw(x, y + 4, 0.52f, 0, dim, ALIGN_LEFT, cnt);
}

/* Videofliken: videolista till vänster, PMF/MPS-uppspelning till höger, helskärm med ✕ */
static void draw_videos(Ui *ui)
{
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float a = ui->intro * smooth(ui->tab_anim);
    float slide = (1 - smooth(ui->tab_anim)) * 10;
    int n = s_nvids;

    /* --- videoförhandsvisning till höger --- */
    float px = PANEL_X, pw = SCREEN_W - MARGIN - PANEL_X, py = MLIST_Y + slide, ph = MROWS * MROW_H - 2;
    if (th->ink) {
        gfx_round_rect(px, py, pw, ph, 10, COLOR_ALPHA(th->ink->border, (int)(235 * a)));
        gfx_round_rect(px + 1, py + 1, pw - 2, ph - 2, 9.2f, COLOR_ALPHA(th->ink->panel, (int)(242 * a)));
    } else {
        gfx_round_rect(px, py, pw, ph, 10, RGBA(255, 255, 255, (int)(16 * a)));
    }
    float bx = px + 10, by = py + 10, bw = pw - 20, bh = ph - 44;
    gfx_round_rect(bx, by, bw, bh, 7, RGBA(18, 19, 24, (int)(210 * a)));

    u32 main_fg = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 dim_fg = ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);
    u32 cap_col = THEME_INK(th, text_dim, TEXT_DIM);

    if (n > 0 && ui->vid_sel < n) {
        Texture *vt = ui->preview_anim > 0 ? preview_frame(VID_PREVIEW + ui->vid_sel) : NULL;
        float va = smooth(ui->preview_anim);
        if (!vt && ui->vid_thumb && ui->vid_thumb_for == ui->vid_sel) {
            vt = ui->vid_thumb; /* MP4: .THM-bilden */
            va = 1;
        }
        if (vt) {
            float s = fminf(bw / vt->w, bh / vt->h);
            float iw = vt->w * s, ih = vt->h * s;
            float ix = bx + (bw - iw) / 2, iy = by + (bh - ih) / 2;
            gfx_glow(ix, iy + 2, iw, ih, 6, RGBA(0, 0, 0, (int)(130 * a * va)));
            gfx_tex(vt, ix, iy, iw, ih, RGBA(255, 255, 255, (int)(255 * a * va)));
        } else {
            gfx_circle(bx + bw / 2, by + bh / 2, 13, RGBA(0, 0, 0, (int)(140 * a)));
            draw_play_glyph(bx + bw / 2 + 1, by + bh / 2, 7.5f, 0,
                            with_alpha(THEME_INK(th, text_inverse, LIGHT), 0.9f * a));
        }
        char info[64];
        int kind = s_vids[ui->vid_sel].kind;
        if (kind == VID_MP4) /* bildens storlek är .THM-bildens, inte videons */
            snprintf(info, sizeof(info), "MP4  ·  %d / %d", ui->vid_sel + 1, n);
        else if (kind == VID_UMD_ISO || kind == VID_UMD_DISC) /* spelas i XMB */
            snprintf(info, sizeof(info), "UMD Video  ·  XMB  ·  %d / %d", ui->vid_sel + 1, n);
        else if (vt)
            snprintf(info, sizeof(info), "%d × %d  ·  %d / %d", vt->w, vt->h, ui->vid_sel + 1, n);
        else
            snprintf(info, sizeof(info), "%d / %d", ui->vid_sel + 1, n);
        text_draw(px + pw / 2, py + ph - 14, 0.48f, 0, with_alpha(cap_col, a), ALIGN_CENTER, info);
    }

    if (!n && media_loading()) {
        text_draw(MARGIN, 120, 0.9f, 0, with_alpha(main_fg, a), ALIGN_LEFT, L(S_LOADING_MEDIA));
        return;
    }
    if (!n) {
        text_draw(MARGIN, 120, 0.9f, 0, with_alpha(main_fg, a), ALIGN_LEFT, L(S_NO_VIDEOS));
        text_draw(MARGIN, 142, 0.62f, 0, with_alpha(dim_fg, a), ALIGN_LEFT, on_root(L(S_HINT_VIDEOS)));
        return;
    }

    /* --- videolistan till vänster --- */
    {
        u32 hcol = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : with_alpha(main_fg, a);
        text_draw(LIB_MARGIN, 46.0f + slide, 0.58f, 1, with_alpha(main_fg, a), ALIGN_LEFT, L(S_TAB_VIDEO));
        char cnt[16];
        snprintf(cnt, sizeof(cnt), "%d", n);
        float hw = text_width(0.58f, 1, L(S_TAB_VIDEO));
        float cw = fmaxf(18.0f, text_width(0.45f, 1, cnt) + 12.0f);
        u32 cbg = th->ink ? COLOR_ALPHA(th->ink->panel, (int)(240 * a)) : COLOR_ALPHA(th->card, (int)(235 * a));
        gfx_round_rect(LIB_MARGIN + hw + 6.0f, 34.5f + slide, cw, 15.0f, 7.5f, cbg);
        text_draw(LIB_MARGIN + hw + 6.0f + cw * 0.5f, 45.0f + slide, 0.45f, 1, hcol, ALIGN_CENTER, cnt);
    }
    float lw = PANEL_X - 14.0f - LIB_MARGIN;
    gfx_clip(0, MLIST_Y - 2, PANEL_X - 8, MROWS * MROW_H + 2);
    int first = (int)floorf(ui->vid_scroll), last = first + MROWS;
    for (int i = first; i <= last && i < n; i++) {
        if (i < 0)
            continue;
        float y = MLIST_Y + (i - ui->vid_scroll) * MROW_H + slide;
        int selected = i == ui->vid_sel;
        if (selected)
            theme_sel_box(th, LIB_MARGIN - 4, y, lw + 8, MROW_H - 2, 7, with_alpha(LIGHT, 0.93f * a));
        u32 main = selected ? with_alpha(THEME_INK(th, sel_ink, DARK), a) : with_alpha(main_fg, a);
        u32 dim = selected ? (th->ink ? with_alpha(th->ink->text_dim, a) : RGBA(70, 72, 80, (int)(255 * a)))
                           : with_alpha(dim_fg, a);

        gfx_round_rect(LIB_MARGIN + 2, y + 6.5f, 13, 10, 2, dim);
        u32 tri_col = selected ? with_alpha(THEME_INK(th, panel_hi, LIGHT), a)
                               : (th->ink ? with_alpha(th->ink->text_inverse, a) : RGBA(24, 25, 30, (int)(255 * a)));
        draw_play_glyph(LIB_MARGIN + 8.8f, y + 11.5f, 3.6f, 0, tri_col);

        char title[100], sub[72];
        text_ellipsis(title, sizeof(title), s_vids[i].title, 0.58f, lw - 28);
        text_ellipsis(sub, sizeof(sub), s_vids[i].sub, 0.44f, lw - 28);
        text_draw(LIB_MARGIN + 20, y + 10.5f, 0.58f, 0, main, ALIGN_LEFT, title);
        text_draw(LIB_MARGIN + 20, y + 20.5f, 0.44f, 0, dim, ALIGN_LEFT, sub);
    }
    gfx_clip_reset();
    ui_draw_scrollbar(PANEL_X - 7.0f, MLIST_Y, MROWS * MROW_H - 4.0f, ui->vid_scroll, (float)MROWS, (float)n, a);

    /* knapptips nere till vänster i fotlist: ✕ Öppna  ○ Tillbaka */
    float x = LIB_MARGIN, y = 257.0f;
    u32 foot_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a));
    const char *open = L(S_F_OPEN), *back = L(S_BACK);
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 0,
                 with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    x += 17.0f;
    text_draw(x, y + 4.5f, 0.56f, 0, foot_col, ALIGN_LEFT, open);
    x += text_width(0.56f, 0, open) + 12.0f;
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 0,
                 with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
    x += 17.0f;
    text_draw(x, y + 4.5f, 0.56f, 0, foot_col, ALIGN_LEFT, back);
}

static void draw_vid_fullscreen(Ui *ui)
{
    const Theme *th = theme_cur();
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(6, 6, 10, 252));
    Texture *vt = preview_frame(VID_PREVIEW + ui->vid_sel);
    if (!vt && ui->vid_thumb_for == ui->vid_sel)
        vt = ui->vid_thumb; /* ← → kan stanna på en MP4: visa dess bild */
    if (vt) {
        float s = fminf((float)SCREEN_W / vt->w, (float)SCREEN_H / vt->h);
        float w = vt->w * s, h = vt->h * s;
        gfx_tex(vt, (SCREEN_W - w) / 2, (SCREEN_H - h) / 2, w, h, RGBA(255, 255, 255, 255));
    }
    float ha = g_reduce_motion ? (ui->fs_hud > 0.0f ? 1.0f : 0.0f) : clampf(ui->fs_hud / 0.4f, 0.0f, 1.0f);
    if (ha <= 0.01f)
        return;
    const char *back = L(S_BACK);
    char cnt[32];
    snprintf(cnt, sizeof(cnt), "%d / %d", ui->vid_sel + 1, s_nvids);
    float w = 17 + text_width(0.52f, 0, back) + 14 + text_width(0.52f, 0, cnt);
    float x = MARGIN, y = 248;
    gfx_round_rect(x - 8, y - 10, w + 16, 20, 10, RGBA(0, 0, 0, (int)(165 * ha)));
    theme_button(th, x + 6, y, 6, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 1,
                 with_alpha(LIGHT, ha), with_alpha(DARK, ha));
    x += 16;
    text_draw(x, y + 4, 0.52f, 0, with_alpha(THEME_INK(th, text_inverse, TEXT_MAIN), ha), ALIGN_LEFT, back);
    x += text_width(0.52f, 0, back) + 14;
    text_draw(x, y + 4, 0.52f, 0, with_alpha(th->ink ? th->ink->inv_dim : TEXT_DIM, ha), ALIGN_LEFT, cnt);
}

/* ✕ Välj  ○ Tillbaka – längst ner i panelerna */
static void draw_select_back(Ui *ui, float x, float y, int on_dark, float a)
{
    const Theme *th = theme_cur();
    u32 fg = on_dark ? THEME_INK(th, text_inverse, TEXT_MAIN)
                     : (th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a)));
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, on_dark,
                 with_alpha(LIGHT, 0.9f * a), with_alpha(DARK, a));
    x += 17;
    text_draw(x, y + 4.5f, 0.52f, 0, with_alpha(fg, a), ALIGN_LEFT, L(S_SELECT));
    x += text_width(0.52f, 0, L(S_SELECT)) + 12;
    theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, on_dark,
                 with_alpha(LIGHT, 0.9f * a), with_alpha(DARK, a));
    text_draw(x + 17, y + 4.5f, 0.52f, 0, with_alpha(fg, a), ALIGN_LEFT, L(S_BACK));
}

/* Sökfliken (🔍): PS5-sökfält med tangentrad och direktfiltrerade spel/appar */
static void draw_search(Ui *ui)
{
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float a = ui->intro * smooth(ui->tab_anim);
    float slide = (1 - smooth(ui->tab_anim)) * 8;
    float launch = ui->launch < 0 ? 0 : smooth(ui->launch);
    a *= 1 - smooth(launch * 2);

    const int *hits;
    int n = collect_search_cached(ui, &hits);

    /* sökfältet högst upp */
    float sx = MARGIN, sy = 42 + slide, sw = SCREEN_W - 2 * MARGIN, sh = 24;
    if (th->ink) {
        u32 fill = ui->search_focus == 0 ? th->ink->sel_fill : th->ink->panel;
        gfx_round_rect(sx, sy, sw, sh, 12, COLOR_ALPHA(fill, (int)(245 * a)));
    } else {
        gfx_round_rect(sx, sy, sw, sh, 12, RGBA(255, 255, 255, (int)((ui->search_focus == 0 ? 28 : 18) * a)));
    }
    draw_search_icon(sx + 14, sy + 12, with_alpha(THEME_INK(th, text, TEXT_MAIN), a));

    char cnt[24];
    snprintf(cnt, sizeof(cnt), "%d", n);
    float cnt_w = text_width(0.54f, 0, cnt);
    text_draw(sx + sw - 12, sy + 16.5f, 0.54f, 0, with_alpha(THEME_INK(th, text_dim, TEXT_DIM), a), ALIGN_RIGHT, cnt);

    float qx0 = sx + 28, qmax = (sx + sw - 18 - cnt_w) - qx0;
    if (qmax < 40)
        qmax = 40;
    gfx_clip(qx0, sy + 2, qmax, sh - 4);
    if (ui->search_query[0]) {
        float qw = text_width(0.62f, 0, ui->search_query);
        float qoff = qw > qmax - 4 ? qw - (qmax - 4) : 0.0f;
        text_draw(qx0 - qoff, sy + 16.5f, 0.62f, 0, with_alpha(THEME_INK(th, text, TEXT_MAIN), a), ALIGN_LEFT, ui->search_query);
        if (ui->search_focus == 0 && ((int)(ui->time * 2.5f) & 1) == 0)
            gfx_rect(qx0 - qoff + 2 + qw, sy + 6, 1.5f, 12, with_alpha(THEME_INK(th, fg_hi, LIGHT), a));
    } else {
        text_draw(qx0, sy + 16.5f, 0.6f, 0, with_alpha(THEME_INK(th, text_muted, TEXT_DIM), a), ALIGN_LEFT, L(S_SEARCH));
    }
    gfx_clip_reset();

    /* tangentbordet till vänster: 7 tangenter per rad */
    float kw = 22, kh = 20, kgap = 3, ky0 = sy + 34;
    for (int k = 0; k < SEARCH_KEY_COUNT; k++) {
        float kx = sx + (k % SEARCH_COLS) * (kw + kgap), ky = ky0 + (k / SEARCH_COLS) * (kh + kgap);
        int sel = k == ui->search_key;
        u32 tc;
        if (th->ink) {
            if (sel && ui->search_focus == 0) {
                gfx_round_rect(kx, ky, kw, kh, 4.5f, with_alpha(th->ink->pill_fill, a));
                tc = with_alpha(th->ink->pill_ink, a);
            } else if (sel) {
                gfx_round_rect(kx, ky, kw, kh, 4.5f, COLOR_ALPHA(th->ink->panel_deep, (int)(245 * a)));
                tc = with_alpha(th->ink->text, a);
            } else {
                gfx_round_rect(kx, ky, kw, kh, 4.5f, COLOR_ALPHA(th->ink->panel_alt, (int)(210 * a)));
                tc = with_alpha(th->ink->text, a);
            }
        } else {
            if (sel) {
                u32 kc = ui->search_focus == 0 ? with_alpha(LIGHT, 0.95f * a) : RGBA(255, 255, 255, (int)(55 * a));
                gfx_round_rect(kx, ky, kw, kh, 4.5f, kc);
            } else {
                gfx_round_rect(kx, ky, kw, kh, 4.5f, RGBA(255, 255, 255, (int)(16 * a)));
            }
            tc = (sel && ui->search_focus == 0) ? with_alpha(DARK, a) : with_alpha(TEXT_MAIN, a);
        }
        char ch = SEARCH_KEYS[k];
        if (ch == ' ') {
            gfx_rect(kx + kw / 2 - 4, ky + kh - 5.5f, 8, 1.6f, tc);
        } else if (ch == '<') {
            float tri[6] = { kx + kw / 2 - 4, ky + kh / 2, kx + kw / 2 + 2.5f, ky + kh / 2 - 3.5f,
                             kx + kw / 2 + 2.5f, ky + kh / 2 + 3.5f };
            gfx_fan(kx + kw / 2, ky + kh / 2, tri, 3, tc);
        } else {
            char s[2] = { ch, 0 };
            text_draw(kx + kw / 2, ky + 13.5f, 0.5f, sel, tc, ALIGN_CENTER, s);
        }
    }

    /* träffarna till höger om tangentbordet */
    float rx = sx + SEARCH_COLS * (kw + kgap) + 9, rw = sx + sw - rx, ry0 = ky0, rh = 31;
    u32 list_main = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 list_dim = ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);
    if (!n) {
        text_draw(rx + rw / 2, ry0 + 60, 0.72f, 0, with_alpha(list_dim, a), ALIGN_CENTER, L(S_NO_RESULTS));
    } else {
        gfx_clip((int)rx - 2, (int)ry0 - 2, (int)rw + 4, (int)(SEARCH_ROWS * rh + 2));
        int first = (int)floorf(ui->search_scroll), last = first + SEARCH_ROWS;
        for (int r = first; r <= last && r < n; r++) {
            if (r < 0)
                continue;
            float y = ry0 + (r - ui->search_scroll) * rh;
            int sel = ui->search_focus == 1 && r == ui->search_sel;
            if (sel)
                theme_sel_box(th, rx, y, rw, rh - 3, 7, with_alpha(LIGHT, 0.94f * a));
            int idx = hits[r];
            const Entry *e = &ui->list->items[idx];
            IconSlot *slot = loader_icon(idx);
            float ix = rx + 6, iy = y + 3.5f, iw = 38, ih = 21;
            if (slot && slot->state == SLOT_READY)
                gfx_tex(slot->tex, ix, iy, iw, ih, RGBA(255, 255, 255, (int)(255 * a)));
            else
                gfx_round_rect(ix, iy, iw, ih, 3,
                               th->ink ? COLOR_ALPHA(th->ink->panel_alt, (int)(235 * a)) : RGBA(32, 34, 42, (int)(220 * a)));

            u32 main = sel ? with_alpha(THEME_INK(th, sel_ink, DARK), a) : with_alpha(list_main, a);
            u32 dim = sel ? (th->ink ? with_alpha(th->ink->text_dim, a) : RGBA(70, 72, 80, (int)(255 * a)))
                          : with_alpha(list_dim, a);
            char title[120];
            text_ellipsis(title, sizeof(title), e->title, 0.6f, rw - 110);
            text_draw(ix + iw + 10, y + 18.5f, 0.6f, 0, main, ALIGN_LEFT, title);
            text_draw(rx + rw - 10, y + 18.0f, 0.48f, 1, dim, ALIGN_RIGHT, type_name(e->type));
        }
        gfx_clip_reset();
        ui_draw_scrollbar(sx + sw + 4.0f, ry0, SEARCH_ROWS * rh - 3.0f,
                          ui->search_scroll, (float)SEARCH_ROWS, (float)n, a);
    }

    {
        float x = LIB_MARGIN, y = 257.0f;
        u32 foot_col = th->ink ? COLOR_ALPHA(th->ink->text, (int)(245 * a)) : RGBA(218, 224, 235, (int)(238 * a));
        const char *ok_lbl = ui->search_focus ? L(S_LAUNCH) : L(S_SELECT);
        theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 0,
                     with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        x += 17.0f;
        text_draw(x, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, ok_lbl);
        x += text_width(0.54f, 0, ok_lbl) + 10.0f;
        if (ui->search_query[0]) {
            const char *del_lbl = L(S_F_DELETE);
            theme_button(th, x + 6.5f, y, 6.5f, BTN_SQUARE, 0,
                         with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
            x += 17.0f;
            text_draw(x, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, del_lbl);
            x += text_width(0.54f, 0, del_lbl) + 10.0f;
        }
        theme_button(th, x + 6.5f, y, 6.5f, ui->confirm_circle ? BTN_CROSS : BTN_CIRCLE, 0,
                     with_alpha(LIGHT, 0.96f * a), with_alpha(DARK, a));
        text_draw(x + 17.0f, y + 4.5f, 0.54f, 0, foot_col, ALIGN_LEFT, L(S_BACK));
    }
}

void ui_draw_toast_pill(const char *msg, float a)
{
    if (!msg || !msg[0] || a <= 0.01f)
        return;
    const Theme *th = theme_cur();
    float max_w = SCREEN_W - 32.0f;
    float sz = text_fit(0.60f, 0.44f, 0, max_w - 32.0f, msg);
    char shown[96];
    text_ellipsis(shown, sizeof(shown), msg, sz, max_w - 32.0f);
    float w = text_width(sz, 0, shown) + 32.0f;
    if (w > max_w)
        w = max_w;
    float x = (SCREEN_W - w) * 0.5f, y = 204.0f;
    gfx_glow(x, y, w, 26.0f, 10.0f, RGBA(0, 0, 0, (int)(150 * a)));
    gfx_round_rect(x, y, w, 26.0f, 7.0f,
                   COLOR_ALPHA(THEME_INK(th, graphite, RGBA(40, 41, 47, 255)), (int)(245 * a)));
    text_draw(SCREEN_W * 0.5f, y + 17.5f, sz, 0,
              COLOR_ALPHA(THEME_INK(th, text_inverse, RGBA(240, 240, 245, 255)), (int)(255 * a)),
              ALIGN_CENTER, shown);
}

static void draw_toast(Ui *ui)
{
    if (ui->toast_time <= 0)
        return;
    float a = clampf(ui->toast_time / 0.4f, 0, 1) * clampf((2.8f - ui->toast_time) / 0.2f, 0, 1);
    ui_draw_toast_pill(ui->toast, a);
}

/* Kategoriväljaren: kategorimappens bg.png över hela skärmen, listan i vänster sidopanel */
static void cc_colors(u32 *top, u32 *bottom);

static void draw_categories(Ui *ui)
{
    const Theme *th = theme_cur();
    float a = smooth(ui->cat_anim);
    if (a <= 0.01f)
        return;
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(8, 8, 12, (int)(205 * a)));
    if (ui->cat_bg && ui->cat_bg_for == ui->cat_sel)
        gfx_tex(ui->cat_bg, 0, 0, SCREEN_W, SCREEN_H, RGBA(205, 205, 210, (int)(255 * a * smooth(ui->cat_bg_fade))));
    gfx_gradient_h(0, 0, 320, SCREEN_H, RGBA(0, 0, 0, (int)(185 * a)), RGBA(0, 0, 0, 0));

    u32 top, bottom;
    cc_colors(&top, &bottom);
    const float sw = 266.0f;
    float sx = -sw * (1.0f - a);
    gfx_glow(sx, 0, sw, SCREEN_H, 14, RGBA(0, 0, 0, (int)(155 * a)));
    gfx_gradient_v(sx, 0, sw, SCREEN_H, with_alpha(top, 0.97f * a), with_alpha(bottom, 0.97f * a));
    u32 border_col = th->ink ? COLOR_ALPHA(th->ink->border, (int)(150 * a)) : RGBA(255, 255, 255, (int)(32 * a));
    gfx_rect(sx + sw - 1.0f, 0, 1.0f, SCREEN_H, border_col);

    u32 inv = THEME_INK(th, text_inverse, TEXT_MAIN);
    u32 inv_dim = th->ink ? th->ink->inv_dim : TEXT_DIM;
    text_draw(sx + 18.0f, 30.0f, 0.88f, 0, with_alpha(inv, a), ALIGN_LEFT, L(S_CATEGORIES));
    gfx_rect(sx + 12.0f, 40.0f, sw - 24.0f, 1.0f, border_col);

    float lw = sw - 24.0f;
    gfx_clip(0, 46, sx + sw, CAT_ROWS * CAT_ROW_H + 6);
    for (int r = 0; r < CAT_ROWS && ui->cat_scroll + r < s_npick; r++) {
        int i = (int)ui->cat_scroll + r, c = s_pick[i];
        float y = 50 + r * CAT_ROW_H;
        int selected = i == ui->cat_sel;
        if (selected)
            theme_sel_box(th, sx + 12.0f, y, lw, CAT_ROW_H - 3, 7, with_alpha(LIGHT, 0.95f * a));
        u32 main = with_alpha(selected ? THEME_INK(th, sel_ink, DARK) : inv, a);
        char name[48], num[12];
        text_ellipsis(name, sizeof(name), cat_title(c), 0.62f, lw - 56);
        snprintf(num, sizeof(num), "%d", s_cat_n[ui->tab][c]);
        text_draw(sx + 22.0f, y + 16.5f, 0.62f, 0, main, ALIGN_LEFT, name);
        u32 cnt_col = selected ? (th->ink ? with_alpha(th->ink->text_dim, a) : RGBA(70, 72, 80, (int)(255 * a)))
                               : with_alpha(inv_dim, a);
        text_draw(sx + sw - 22.0f, y + 16.5f, 0.52f, 0, cnt_col, ALIGN_RIGHT, num);
    }
    gfx_clip_reset();
    ui_draw_scrollbar(sx + sw - 7.0f, 50.0f, CAT_ROWS * CAT_ROW_H - 4.0f,
                      ui->cat_scroll, (float)CAT_ROWS, (float)s_npick, a);
    draw_select_back(ui, sx + 18.0f, 250.0f, 1, a);
}

/* Control Center: ikonerna ritas med enkla former i färgen c, med "hål" i bakgrundsfärgen bg */
static void draw_cc_glyph(int item, float cx, float cy, u32 c, u32 bg)
{
    switch (item) {
    case CC_MUSIC:
        draw_play_glyph(cx, cy, 8, music_state() == MUSIC_PLAYING, c);
        break;
    case CC_SLEEP: /* måne */
        gfx_circle(cx, cy, 8, c);
        gfx_circle(cx + 4, cy - 3, 6.8f, bg);
        break;
    case CC_STANDBY: /* [medhatk] Standby Screen clock glyph (circle + 12/3 o'clock hands) */
        gfx_circle(cx, cy, 8.5f, c);
        gfx_circle(cx, cy, 6.5f, bg);
        gfx_round_rect(cx - 0.9f, cy - 5.0f, 1.8f, 5.9f, 0.9f, c);
        gfx_round_rect(cx - 0.9f, cy - 0.9f, 4.9f, 1.8f, 0.9f, c);
        break;
    case CC_USB:
        ui_draw_mask_icon(UI_ICON_CC_USB, cx, cy, c);
        break;
    case CC_FILES: /* mapp */
        gfx_round_rect(cx - 9, cy - 7.5f, 8, 5, 1.5f, c);
        gfx_round_rect(cx - 9, cy - 5, 18, 12, 2, c);
        break;
    case CC_SCREENSHOT: /* kamera */
        gfx_round_rect(cx - 4, cy - 8, 8, 4, 1.5f, c);
        gfx_round_rect(cx - 9.5f, cy - 5.5f, 19, 13, 2.5f, c);
        gfx_circle(cx, cy + 1, 4.2f, bg);
        gfx_circle(cx, cy + 1, 2.4f, c);
        break;
    case CC_SETTINGS: /* kugghjul */
        ui_draw_mask_icon(UI_ICON_CC_GEAR, cx, cy, c);
        break;
    case CC_XMB:
        text_draw(cx, cy + 4, 0.45f, 1, c, ALIGN_CENTER, "XMB");
        break;
    case CC_RESTART: { /* ring med pil */
        gfx_circle(cx, cy, 8.5f, c);
        gfx_circle(cx, cy, 6, bg);
        gfx_rect(cx, cy - 10, 10, 8, bg);
        float tri[6] = { cx - 1, cy - 12.5f, cx + 4.5f, cy - 7.25f, cx - 1, cy - 2 };
        gfx_fan(cx + 1, cy - 7.25f, tri, 3, c);
        break;
    }
    default: /* av/på-symbolen */
        gfx_circle(cx, cy + 1, 8.5f, c);
        gfx_circle(cx, cy + 1, 6, bg);
        gfx_rect(cx - 3.5f, cy - 11, 7, 9, bg);
        gfx_round_rect(cx - 1.4f, cy - 10, 2.8f, 10, 1.4f, c);
        break;
    }
}

/* Panelens färg: temats (som inställningarna, lite mörkare för texten) – grå med egen bakgrundsbild */
static void cc_colors(u32 *top, u32 *bottom)
{
    const Theme *t = theme_cur();
    if (t->ink) {
        *top = t->ink->graphite_soft;
        *bottom = t->ink->graphite;
        return;
    }
    if (g_wallpaper[0]) {
        *top = RGBA(48, 49, 55, 255);
        *bottom = RGBA(26, 27, 31, 255);
        return;
    }
    *top = mix(t->stop, RGBA(0, 0, 0, 255), 0.25f);
    *bottom = mix(t->sbottom, RGBA(0, 0, 0, 255), 0.1f);
}

/* "Spelas nu" ovanför panelen, som musikkortet i PS5:s Control Center */
static void draw_cc_music(Ui *ui, float x, float y, float a, u32 bg)
{
    /* bara medan musik spelar – pausas den tonas kortet ut */
    static float shown, last;
    float dt = clampf(ui->time - last, 0, 0.05f);
    last = ui->time;
    if (ui->cc_open && ui->cc_anim < 0.15f) /* panelen öppnas: inget kvar från förra gången */
        shown = music_state() == MUSIC_PLAYING;
    shown = clampf(shown + (music_state() == MUSIC_PLAYING ? 6 : -6) * dt, 0, 1);
    int cur = music_current();
    const Track *t = cur >= 0 ? music_track(cur) : NULL;
    if (!t || shown <= 0)
        return;
    const Theme *th = theme_cur();
    a *= smooth(shown);
    const float w = 206, h = 46, as = 34;
    static char title[80], artist[64];
    static int text_for = -2, text_gen = -1;
    if (text_for != cur || text_gen != music_generation()) {
        text_ellipsis(title, sizeof(title), t->title, 0.56f, w - as - 44);
        text_ellipsis(artist, sizeof(artist), t->artist[0] ? t->artist : L(S_UNKNOWN_ARTIST), 0.46f, w - as - 44);
        text_for = cur;
        text_gen = music_generation();
    }
    gfx_glow(x, y + 2, w, h, 8, RGBA(0, 0, 0, (int)(120 * a)));
    gfx_round_rect(x, y, w, h, 12, with_alpha(bg, 0.96f * a));
    float ax = x + 6, ay = y + 6;
    gfx_round_rect(ax, ay, as, as, 7,
                   th->ink ? COLOR_ALPHA(th->ink->graphite, (int)(255 * a)) : RGBA(70, 72, 84, (int)(255 * a)));
    u32 inv = THEME_INK(th, text_inverse, LIGHT);
    draw_note(ax + as / 2, ay + as / 2, 16, with_alpha(inv, 0.9f * a));
    if (ui->cover && ui->cover_for == cur)
        gfx_tex(ui->cover, ax, ay, as, as, RGBA(255, 255, 255, (int)(255 * a * smooth(ui->cover_fade))));
    text_draw(ax + as + 9, y + 20, 0.56f, 0, with_alpha(THEME_INK(th, text_inverse, TEXT_MAIN), a), ALIGN_LEFT, title);
    text_draw(ax + as + 9, y + 35, 0.46f, 0,
              th->ink ? COLOR_ALPHA(th->ink->inv_dim, (int)(220 * a)) : with_alpha(TEXT_DIM, a), ALIGN_LEFT, artist);
    draw_play_glyph(x + w - 18, y + h / 2, 6, music_state() == MUSIC_PLAYING, with_alpha(inv, a));
}

/* [medhatk] Control Center: Left sidebar overlay (Steam Deck Quick Access style).
 * Slides in from the left side of the screen over the current view.
 * Displays all options vertically as text only with smooth selection animation. */
static void draw_cc(Ui *ui)
{
    const Theme *th = theme_cur();
    float t = ui->cc_anim;
    if (t <= 0)
        return;
    float e = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); /* smooth cubic ease-out */
    u32 top, bottom;
    cc_colors(&top, &bottom);

    /* Dim overlay across the underlying screen */
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(165 * e)));

    /* Sidebar dimensions & slide-in from left */
    const float sw = 174.0f;
    float sx = -sw * (1.0f - e);

    /* Shadow / glow to the right of the sidebar */
    gfx_glow(sx, 0, sw, SCREEN_H, 16, RGBA(0, 0, 0, (int)(160 * e)));

    /* Sidebar background panel */
    gfx_gradient_v(sx, 0, sw, SCREEN_H, with_alpha(top, 0.98f * e), with_alpha(bottom, 0.98f * e));

    /* Vertical divider line on the right edge */
    u32 border_col = th->ink ? COLOR_ALPHA(th->ink->border, (int)(140 * e)) : RGBA(255, 255, 255, (int)(32 * e));
    gfx_rect(sx + sw - 1.0f, 0, 1.0f, SCREEN_H, border_col);

    /* Vertical option list with subtle group dividers */
    const float row_h = 22.0f;
    const float div_gap = 4.0f;
    const float list_y = 8.0f;
    const float iw = sw - 14.0f;
    const float ih = 20.0f;
    float ix = sx + 7.0f;
    float row_y[CC_COUNT];
    float cur_y = list_y;
    for (int k = 0; k < CC_COUNT; k++) {
        row_y[k] = cur_y;
        cur_y += row_h;
        if (k == CC_SCREENSHOT || k == CC_STANDBY || k == CC_SETTINGS)
            cur_y += div_gap;
    }

    int p0 = (int)clampf(floorf(ui->cc_pos), 0, CC_COUNT - 1);
    int p1 = (int)clampf(p0 + 1, 0, CC_COUNT - 1);
    float pf = clampf(ui->cc_pos - p0, 0.0f, 1.0f);
    float hy = lerpf(row_y[p0], row_y[p1], pf) + (row_h - ih) * 0.5f;
    gfx_glow(ix, hy + 1.0f, iw, ih, 6, RGBA(0, 0, 0, (int)(80 * e)));
    u32 sel_bg = THEME_INK(th, sel_fill, LIGHT);
    int cc_conf_kind = !ui->cc_confirm        ? THEME_ACT_NEUTRAL
                     : (ui->cc_sel == CC_OFF) ? THEME_ACT_DANGER
                                              : THEME_ACT_WARN;
    if (ui->cc_confirm && theme_has_semantic_actions(th))
        theme_action_box(th, ix, hy, iw, ih, 7.0f, cc_conf_kind, 1, sel_bg, 0, e);
    else
        theme_sel_box(th, ix, hy, iw, ih, 7.0f, with_alpha(sel_bg, e));

    u32 sel_fg = THEME_INK(th, sel_ink, DARK);
    u32 idle_fg = THEME_INK(th, text_inverse, LIGHT);
    u32 div_col = th->ink ? COLOR_ALPHA(th->ink->border, (int)(110 * e)) : RGBA(255, 255, 255, (int)(26 * e));

    for (int k = 0; k < CC_COUNT; k++) {
        float ry = row_y[k];
        int is_conf = (k == ui->cc_sel && ui->cc_confirm);
        const char *label = is_conf ? L(S_CONFIRM) : cc_label(k);
        float f = clampf(1.0f - fabsf(k - ui->cc_pos), 0.0f, 1.0f);
        u32 base_tc = mix(idle_fg, sel_fg, f);
        if (is_conf) {
            base_tc = theme_has_semantic_actions(th)
                    ? theme_action_ink(th, cc_conf_kind, 1, sel_fg, idle_fg)
                    : THEME_INK(th, err, RGBA(205, 48, 40, 255));
        }
        u32 tc = with_alpha(base_tc, (0.76f + 0.24f * f) * e);
        int bold = (k == ui->cc_sel);
        float max_w = iw - 22.0f;
        float sz = text_fit(0.56f, 0.43f, bold, max_w, label);
        text_draw(ix + 11.0f, ry + 15.0f, sz, bold, tc, ALIGN_LEFT, label);
        if (k == CC_SCREENSHOT || k == CC_STANDBY || k == CC_SETTINGS)
            gfx_rect(ix + 4.0f, ry + row_h + 1.5f, iw - 8.0f, 1.0f, div_col);
    }

    gfx_rect(ix + 2.0f, FOOTER_Y, iw - 4.0f, 1.0f, div_col);
    draw_select_back(ui, ix + 6.0f, 257.0f, 1, e);

    /* "Now playing" mini-card next to the sidebar when music is playing (above the main footer bar) */
    draw_cc_music(ui, sx + sw + 14.0f, FOOTER_Y - 56.0f, e, top);
}

/* Quick Settings (START): right-side drawer with Volume, Brightness, CPU clock, and Music controls. */
static void draw_qs(Ui *ui)
{
    const Theme *th = theme_cur();
    float t = ui->qs_anim;
    if (t <= 0)
        return;
    float e = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    u32 top, bottom;
    cc_colors(&top, &bottom);

    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(125 * e)));

    const float qw = 196.0f;
    float qx = SCREEN_W - qw * e;
    gfx_glow(qx, 0, qw, SCREEN_H, 16, RGBA(0, 0, 0, (int)(160 * e)));
    gfx_gradient_v(qx, 0, qw, SCREEN_H, with_alpha(top, 0.98f * e), with_alpha(bottom, 0.98f * e));

    u32 border_col = th->ink ? COLOR_ALPHA(th->ink->border, (int)(140 * e)) : RGBA(255, 255, 255, (int)(32 * e));
    gfx_rect(qx, 0, 1.0f, SCREEN_H, border_col);

    u32 hdr_fg = THEME_INK(th, text_inverse, TEXT_MAIN);
    float hsz = text_fit(0.72f, 0.50f, 1, qw - 24.0f, L(S_QUICK_SETTINGS));
    text_draw(qx + 12.0f, 23.0f, hsz, 1, with_alpha(hdr_fg, e), ALIGN_LEFT, L(S_QUICK_SETTINGS));
    gfx_rect(qx + 10.0f, 32.0f, qw - 20.0f, 1.0f,
             th->ink ? COLOR_ALPHA(th->ink->border, (int)(110 * e)) : RGBA(255, 255, 255, (int)(24 * e)));

    int cur = music_current(), mstate = music_state();
    int has_music = cur >= 0 && mstate != MUSIC_STOPPED;
    float cx = qx + 10.0f, cw = qw - 20.0f;
    float ys[QS_COUNT] = { 40.0f, 87.0f, 134.0f, 175.0f };
    float hs[QS_COUNT] = { 40.0f, 40.0f, 34.0f, has_music ? 68.0f : 42.0f };

    u32 card_idle = th->ink ? COLOR_ALPHA(th->ink->graphite_soft, (int)(185 * e)) : RGBA(255, 255, 255, (int)(14 * e));
    for (int k = 0; k < QS_COUNT; k++)
        gfx_round_rect(cx, ys[k], cw, hs[k], 8.0f, card_idle);

    int i0 = (int)clampf(floorf(ui->qs_pos), 0, QS_COUNT - 1);
    int i1 = (int)clampf(i0 + 1, 0, QS_COUNT - 1);
    float frac = clampf(ui->qs_pos - i0, 0.0f, 1.0f);
    float hy = lerpf(ys[i0], ys[i1], frac);
    float hh = lerpf(hs[i0], hs[i1], frac);
    if (th->ink) {
        theme_sel_box(th, cx, hy, cw, hh, 8.0f, with_alpha(th->ink->sel_fill, e));
    } else {
        u32 sel_bg = g_theme == 0 ? RGBA(30, 44, 66, (int)(185 * e)) : RGBA(255, 255, 255, (int)(30 * e));
        gfx_round_rect(cx, hy, cw, hh, 8.0f, sel_bg);
    }

    float sx = cx + 10.0f, sw = cw - 20.0f;
    for (int k = 0; k < QS_COUNT; k++) {
        int sel = (k == ui->qs_sel);
        int light_sel = sel && th->ink && !th->ink->dark;
        u32 fg = with_alpha(sel ? THEME_INK(th, sel_ink, TEXT_MAIN) : THEME_INK(th, text_inverse, TEXT_MAIN), e);
        u32 dim = with_alpha(sel ? (th->ink ? th->ink->text_dim : TEXT_DIM) : (th->ink ? th->ink->inv_dim : TEXT_DIM), e);
        u32 track = th->ink ? (light_sel ? COLOR_ALPHA(th->ink->panel_deep, (int)(170 * e))
                                         : COLOR_ALPHA(th->ink->border, (int)(140 * e)))
                            : RGBA(255, 255, 255, (int)(40 * e));
        u32 accent = with_alpha(th->ink ? (light_sel ? th->ink->sel_ink
                                                     : (th->ink->dark ? th->ink->toggle_on : th->ink->sym[THEME_SYM_CROSS]))
                                        : (g_theme == 0 ? RGBA(37, 99, 210, 255) : th->accent), e);
        u32 knob = with_alpha(th->ink ? (light_sel ? th->ink->sel_ink : th->ink->knob) : LIGHT, e);
        int lum_acc = (accent & 0xFF) + ((accent >> 8) & 0xFF) + ((accent >> 16) & 0xFF);
        u32 on_acc = with_alpha(lum_acc > 430 ? DARK : LIGHT, e);

        if (k == QS_VOLUME) {
            char vtxt[16];
            if (ui->qs_vol >= 0)
                snprintf(vtxt, sizeof(vtxt), "%d / 30", ui->qs_vol);
            else
                snprintf(vtxt, sizeof(vtxt), "--");
            text_draw(cx + 10.0f, ys[k] + 15.0f, 0.54f, sel, fg, ALIGN_LEFT, L(S_VOLUME));
            text_draw(cx + cw - 10.0f, ys[k] + 15.0f, 0.50f, 0, dim, ALIGN_RIGHT, vtxt);
            float by = ys[k] + 27.0f;
            gfx_round_rect(sx, by, sw, 4.0f, 2.0f, track);
            if (ui->qs_vol >= 0) {
                float fw = sw * (ui->qs_vol / 30.0f);
                if (fw > 1.0f)
                    gfx_round_rect(sx, by, fmaxf(4.0f, fw), 4.0f, 2.0f, accent);
                gfx_circle(sx + fw, by + 2.0f, sel ? 4.5f : 3.8f, knob);
            }
        } else if (k == QS_BRIGHTNESS) {
            char btxt[16];
            if (ui->qs_br_n > 0)
                snprintf(btxt, sizeof(btxt), "%d / %d", ui->qs_br_idx + 1, ui->qs_br_n);
            else
                snprintf(btxt, sizeof(btxt), "--");
            text_draw(cx + 10.0f, ys[k] + 15.0f, 0.54f, sel, fg, ALIGN_LEFT, L(S_BRIGHTNESS));
            text_draw(cx + cw - 10.0f, ys[k] + 15.0f, 0.50f, 0, dim, ALIGN_RIGHT, btxt);
            int nseg = ui->qs_br_n > 0 ? ui->qs_br_n : 4;
            float gap = 3.0f, seg_w = (sw - (nseg - 1) * gap) / nseg, by = ys[k] + 27.0f;
            for (int s = 0; s < nseg; s++) {
                int on = ui->qs_br_n > 0 && s <= ui->qs_br_idx;
                gfx_round_rect(sx + s * (seg_w + gap), by, seg_w, 4.5f, 2.2f, on ? accent : track);
            }
        } else if (k == QS_CPU) {
            static const char *const clk_names[CLOCK_COUNT] = {
                "Auto", "133 MHz", "222 MHz", "333 MHz", "383 MHz", "403 MHz", "423 MHz", "443 MHz"
            };
            int cidx = g_cfw.clock_game < CLOCK_COUNT ? g_cfw.clock_game : 0;
            char ctxt[24];
            snprintf(ctxt, sizeof(ctxt), sel ? "< %s >" : "%s", clk_names[cidx]);
            float vsz = text_fit(0.52f, 0.40f, 0, cw * 0.48f, ctxt);
            float vw = text_width(vsz, 0, ctxt) + 8.0f;
            float lsz = text_fit(0.54f, 0.40f, sel, cw - 20.0f - vw, L(S_CPU_GAME));
            text_draw(cx + 10.0f, ys[k] + 21.0f, lsz, sel, fg, ALIGN_LEFT, L(S_CPU_GAME));
            text_draw(cx + cw - 10.0f, ys[k] + 21.0f, vsz, 0, sel ? accent : dim, ALIGN_RIGHT, ctxt);
        } else if (k == QS_MUSIC) {
            if (has_music) {
                const Track *tr = music_track(cur);
                if (mstate == MUSIC_PLAYING) {
                    for (int b = 0; b < 3; b++) {
                        float bh = g_reduce_motion ? (5.0f + (b == 1 ? 3.0f : 0.0f))
                                                   : (3.0f + 6.0f * (0.5f + 0.5f * sinf(ui->time * (7.0f + b * 2.3f) + b)));
                        gfx_rect(cx + 10.0f + b * 3.5f, ys[k] + 15.0f - bh, 2.2f, bh, accent);
                    }
                } else {
                    draw_note(cx + 14.0f, ys[k] + 11.5f, 9.0f, accent);
                }
                char mtitle[80], martist[64];
                text_ellipsis_bold(mtitle, sizeof(mtitle), tr ? tr->title : "", 0.52f, sel, cw - 34.0f);
                text_ellipsis(martist, sizeof(martist), (tr && tr->artist[0]) ? tr->artist : L(S_UNKNOWN_ARTIST), 0.44f, cw - 20.0f);
                text_draw(cx + 24.0f, ys[k] + 15.0f, 0.52f, sel, fg, ALIGN_LEFT, mtitle);
                text_draw(cx + 10.0f, ys[k] + 26.5f, 0.44f, 0, dim, ALIGN_LEFT, martist);

                float el = music_elapsed(), du = music_duration(), pby = ys[k] + 33.5f;
                gfx_round_rect(sx, pby, sw, 2.5f, 1.25f, track);
                if (du > 0.0f) {
                    float fw = fmaxf(3.0f, sw * clampf(el / du, 0.0f, 1.0f));
                    gfx_round_rect(sx, pby, fw, 2.5f, 1.25f, accent);
                }

                float tx = qx + qw * 0.5f, ty = ys[k] + 52.0f;
                int p_act = ui->qs_step_time > 0.0f && ui->qs_step_dir < 0;
                int n_act = ui->qs_step_time > 0.0f && ui->qs_step_dir > 0;
                u32 step_bg = light_sel ? COLOR_ALPHA(th->ink->panel_deep, (int)(170 * e))
                                        : (th->ink ? COLOR_ALPHA(th->ink->panel, (int)(220 * e)) : RGBA(255, 255, 255, (int)(26 * e)));
                gfx_round_rect(tx - 44.0f, ty - 8.5f, 24.0f, 17.0f, 4.0f, p_act ? accent : step_bg);
                draw_seek_glyph(tx - 32.0f, ty, 4.0f, -1, p_act ? on_acc : fg);
                gfx_circle(tx, ty, 9.5f, accent);
                draw_play_glyph(tx, ty, 5.4f, mstate == MUSIC_PLAYING, on_acc);
                gfx_round_rect(tx + 20.0f, ty - 8.5f, 24.0f, 17.0f, 4.0f, n_act ? accent : step_bg);
                draw_seek_glyph(tx + 32.0f, ty, 4.0f, 1, n_act ? on_acc : fg);
            } else {
                text_draw(cx + 10.0f, ys[k] + 17.0f, 0.54f, sel, fg, ALIGN_LEFT, L(S_TAB_MUSIC));
                text_draw(cx + cw - 10.0f, ys[k] + 17.0f, 0.48f, 0, music_count() > 0 ? accent : dim,
                          ALIGN_RIGHT, music_count() > 0 ? L(S_PLAY) : L(S_OFF));
                char empty_m[64];
                text_ellipsis(empty_m, sizeof(empty_m), L(S_NOTHING_PLAYING), 0.44f, cw - 20.0f);
                text_draw(cx + 10.0f, ys[k] + 32.0f, 0.44f, 0, dim, ALIGN_LEFT, empty_m);
            }
        }
    }

    float hx = qx + 12.0f, hy_f = 257.0f;
    hx += key_cap(hx, hy_f, "START", e) + 5.0f;
    text_draw(hx, hy_f + 4.5f, 0.48f, 0, with_alpha(hdr_fg, 0.85f * e), ALIGN_LEFT, L(S_BACK));
    if (ui->qs_sel == QS_MUSIC && (has_music || music_count() > 0)) {
        const char *plbl = mstate == MUSIC_PLAYING ? L(S_PAUSE) : L(S_PLAY);
        float px_f = qx + qw - 12.0f - text_width(0.48f, 0, plbl) - 16.0f;
        if (px_f > hx + text_width(0.48f, 0, L(S_BACK)) + 8.0f) {
            theme_button(th, px_f + 6.0f, hy_f, 6.0f, ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 1,
                         with_alpha(LIGHT, 0.96f * e), with_alpha(DARK, e));
            text_draw(px_f + 16.0f, hy_f + 4.5f, 0.48f, 0, with_alpha(hdr_fg, 0.85f * e), ALIGN_LEFT, plbl);
        }
    } else if (ui->qs_sel != QS_MUSIC) {
        u32 arr = with_alpha(hdr_fg, 0.85f * e);
        float ax = qx + qw - 27.0f;
        float l[6] = { ax, hy_f, ax + 6.0f, hy_f - 4.0f, ax + 6.0f, hy_f + 4.0f };
        gfx_fan(ax + 3.0f, hy_f, l, 3, arr);
        float r[6] = { ax + 15.0f, hy_f, ax + 9.0f, hy_f - 4.0f, ax + 9.0f, hy_f + 4.0f };
        gfx_fan(ax + 12.0f, hy_f, r, 3, arr);
    }
}

static void draw_empty(Ui *ui)
{
    const Theme *th = theme_cur();
    float art_a = ui_art_alpha(ui);
    float a = ui->intro * smooth(ui->tab_anim);
    const char *title = ui->tab == TAB_APPS ? L(S_NO_APPS) : L(S_NO_GAMES);
    const char *hint = on_root(L(ui->tab == TAB_APPS ? S_HINT_APPS : S_HINT_GAMES));
    text_draw(MARGIN, 120, 0.9f, 0,
              with_alpha(ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a), a), ALIGN_LEFT, title);
    text_draw(MARGIN, 142, 0.62f, 0,
              with_alpha(ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a), a), ALIGN_LEFT, hint);
}

static float rounded_tex_inset(float distance, float radius)
{
    if (distance >= radius)
        return 0.0f;
    float edge = radius - distance;
    return radius - sqrtf(fmaxf(0.0f, radius * radius - edge * edge));
}

/* Draw a texture through thin horizontal slices so its corners follow the card's rounded shape. */
static void draw_rounded_tex(const Texture *tex, float x, float y, float w, float h, float radius, u32 tint)
{
    if (!tex || w <= 0 || h <= 0)
        return;
    if (radius <= 0.5f) {
        gfx_tex(tex, x, y, w, h, tint);
        return;
    }

    float limit = fminf(w, h) * 0.5f;
    if (radius > limit)
        radius = limit;
    const float step = 2.0f;
    int bands = (int)ceilf(radius / step);
    for (int i = 0; i < bands; i++) {
        float by = i * step;
        float bh = fminf(step, radius - by);
        float inset = rounded_tex_inset(by, radius);
        float sx = (inset / w) * tex->w;
        float sw = ((w - 2.0f * inset) / w) * tex->w;
        float sy = (by / h) * tex->h;
        float sh = (bh / h) * tex->h;
        gfx_tex_sub(tex, sx, sy, sw, sh, x + inset, y + by, w - 2.0f * inset, bh, tint);

        float bottom_y = h - by - bh;
        float bottom_inset = rounded_tex_inset(by, radius);
        sy = (bottom_y / h) * tex->h;
        sh = (bh / h) * tex->h;
        gfx_tex_sub(tex, bottom_inset / w * tex->w, sy,
                    ((w - 2.0f * bottom_inset) / w) * tex->w, sh,
                    x + bottom_inset, y + bottom_y, w - 2.0f * bottom_inset, bh, tint);
    }

    float middle_y = radius, middle_h = h - 2.0f * radius;
    if (middle_h > 1.0f)
        gfx_tex_sub(tex, 0, (middle_y / h) * tex->h, tex->w, (middle_h / h) * tex->h,
                    x, y + middle_y, w, middle_h, tint);
}

static void fmt_size_bytes(char *out, int size, u64 b)
{
    if (b >= 1024ULL * 1024 * 1024)
        snprintf(out, size, "%.1f GB", (float)(b / (1024.0f * 1024.0f)) / 1024.0f);
    else if (b >= 1024ULL * 1024)
        snprintf(out, size, "%.1f MB", (float)b / (1024.0f * 1024.0f));
    else if (b >= 1024ULL)
        snprintf(out, size, "%u KB", (unsigned)(b / 1024ULL));
    else
        snprintf(out, size, "%u B", (unsigned)b);
}

static void draw_delete_confirm(const Ui *ui)
{
    const Theme *th = theme_cur();
    float a = smooth(ui->del_anim);
    if (a <= 0.01f)
        return;

    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(145 * a)));
    float w = 340.0f, h = 152.0f;
    float x = (SCREEN_W - w) * 0.5f;
    float y = (SCREEN_H - h) * 0.5f + (1.0f - a) * 6.0f;
    gfx_glow(x, y, w, h, 12.0f, RGBA(0, 0, 0, (int)(170 * a)));
    if (th->ink) {
        gfx_round_rect(x, y, w, h, 10.0f, COLOR_ALPHA(th->ink->border, (int)(255 * a)));
        gfx_round_rect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 9.2f, COLOR_ALPHA(th->ink->panel, (int)(255 * a)));
    } else {
        gfx_round_rect(x, y, w, h, 10.0f, RGBA(32, 35, 44, (int)(245 * a)));
    }

    u32 danger_col = THEME_INK(th, err, POPUP_DANGER);
    u32 main_col = THEME_INK(th, text, TEXT_MAIN);
    u32 dim_col = THEME_INK(th, text_dim, TEXT_DIM);

    text_draw(x + 16.0f, y + 26.0f, 0.68f, 1, with_alpha(danger_col, a), ALIGN_LEFT, L(S_DEL_GAME_CONFIRM));

    char buf[160];
    text_ellipsis_bold(buf, sizeof(buf), ui->del_entry.title, 0.58f, 1, w - 32.0f);
    text_draw(x + 16.0f, y + 48.0f, 0.58f, 1, with_alpha(main_col, a), ALIGN_LEFT, buf);

    const char *slash = strrchr(ui->del_entry.path, '/');
    const char *fname = (slash && slash[1]) ? slash + 1 : ui->del_entry.path;
    text_ellipsis(buf, sizeof(buf), fname, 0.48f, w - 32.0f);
    text_draw(x + 16.0f, y + 66.0f, 0.48f, 0, with_alpha(dim_col, a), ALIGN_LEFT, buf);

    int is_ef0 = !strncasecmp(ui->del_entry.path, "ef0:", 4);
    char sz[32], meta_line[128];
    fmt_size_bytes(sz, sizeof(sz), ui->del_size);
    snprintf(meta_line, sizeof(meta_line), "%s  ·  %s  ·  %s",
             is_ef0 ? "ef0:" : "ms0:", L(is_ef0 ? S_F_INTERNAL : S_F_MS), sz);
    text_ellipsis(buf, sizeof(buf), meta_line, 0.48f, w - 32.0f);
    text_draw(x + 16.0f, y + 84.0f, 0.48f, 0, with_alpha(dim_col, a), ALIGN_LEFT, buf);

    const char *btns[2] = { L(S_F_DELETE), L(S_F_CANCEL) };
    float bw = 144.0f, bh = 28.0f, by = y + h - 42.0f;
    for (int i = 0; i < 2; i++) {
        float bx = x + 16.0f + i * (bw + 20.0f);
        int sel = (ui->del_sel == i);
        int kind = (i == 0) ? THEME_ACT_DANGER : THEME_ACT_NEUTRAL;
        u32 idle_bg = th->ink ? th->ink->panel_alt : RGBA(48, 52, 64, 220);
        u32 idle_ink = (i == 0) ? THEME_INK(th, err, POPUP_DANGER) : main_col;
        u32 sel_ink = (i == 0) ? THEME_INK(th, err, RGBA(195, 48, 38, 255)) : THEME_INK(th, sel_ink, DARK);
        theme_action_box(th, bx, by, bw, bh, 7.0f, kind, sel, LIGHT, idle_bg, a);
        u32 col = theme_action_ink(th, kind, sel, sel_ink, idle_ink);
        text_draw(bx + bw * 0.5f, by + 18.5f, 0.58f, sel, with_alpha(col, a), ALIGN_CENTER, btns[i]);
    }
}

static void draw_launch_confirm(Ui *ui)
{
    const Theme *th = theme_cur();
    float a = smooth(ui->launch_confirm_anim);
    float scale = lerpf(0.92f, 1.0f, a);
    const float w = 300.0f * scale, h = 160.0f * scale;
    const float x = (SCREEN_W - w) * 0.5f;
    const float y = (SCREEN_H - h) * 0.5f + (1.0f - a) * 5.0f;
    const float cx = SCREEN_W * 0.5f;
    int idx = ui_selected(ui);
    int has_bg = ui->bg_cur && ui->bg_index == idx;
    u32 panel = th->ink ? COLOR_ALPHA(th->ink->panel, (int)(242 * a)) : RGBA(20, 25, 35, (int)(238 * a));
    u32 main_text = has_bg ? THEME_INK(th, text_inverse, TEXT_MAIN) : THEME_INK(th, text, TEXT_MAIN);
    u32 accent = theme_toggle_on(th);

    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(125 * a)));
    gfx_glow(x, y + 3.0f * scale, w, h, 10.0f * scale, RGBA(0, 0, 0, (int)(120 * a)));
    if (th->ink) {
        gfx_round_rect(x, y, w, h, 10.0f * scale, COLOR_ALPHA(th->ink->border, (int)(240 * a)));
        gfx_round_rect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 9.2f * scale, panel);
    } else {
        gfx_round_rect(x, y, w, h, 10.0f * scale, panel);
    }

    if (has_bg) {
        draw_rounded_tex(ui->bg_cur, x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 9.2f * scale,
                         RGBA(255, 255, 255, (int)(255 * a)));
        gfx_round_rect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 9.2f * scale,
                       RGBA(8, 11, 19, (int)(135 * a)));
    }

    IconSlot *slot = loader_icon(idx);
    float icon_w = 78.0f * scale, icon_h = 43.0f * scale;
    float icon_x = cx - icon_w * 0.5f, icon_y = y + 14.0f * scale;
    if (slot && slot->state == SLOT_READY && slot->tex) {
        gfx_round_rect(icon_x - 3.0f * scale, icon_y - 3.0f * scale,
                       icon_w + 6.0f * scale, icon_h + 6.0f * scale, 8.0f * scale,
                       RGBA(8, 11, 19, (int)(130 * a)));
        gfx_tex(slot->tex, icon_x, icon_y, icon_w, icon_h, RGBA(255, 255, 255, (int)(255 * a)));
    } else {
        gfx_circle(cx, icon_y + icon_h * 0.5f, 20.0f * scale, COLOR_ALPHA(accent, (int)(56 * a)));
        text_draw(cx, icon_y + icon_h * 0.5f + 5.0f * scale, 0.72f * scale, 1,
                  with_alpha(main_text, a), ALIGN_CENTER, "?");
    }
    if (idx >= 0) {
        char item_name[96] = "";
        float max_name_w = w - 28.0f * scale;
        text_ellipsis(item_name, sizeof(item_name), ui->list->items[idx].title, 0.60f * scale, max_name_w);
        float name_scale = text_fit(0.60f * scale, 0.46f * scale, 1, max_name_w, item_name);
        text_draw(cx, y + 76.0f * scale, name_scale, 1, with_alpha(main_text, a), ALIGN_CENTER, item_name);
    }

    text_draw(cx, y + 96.0f * scale, 0.52f * scale, 0, with_alpha(main_text, a), ALIGN_CENTER,
              L(S_LAUNCH_CONFIRM));

    const char *plbl = L(S_PLAY);
    float ptw = text_width(0.48f * scale, 1, plbl);
    float bw = fmaxf(92.0f * scale, 32.0f * scale + ptw);
    const float bh = 25.0f * scale;
    const float bx = cx - bw * 0.5f, by = y + 111.0f * scale;
    u32 play_bg = (th->ink && th->ink->switch_on) ? th->ink->switch_on : RGBA(24, 130, 74, 255);
    u32 play_fg = (th->ink && th->ink->confirm_ink) ? th->ink->confirm_ink : RGBA(255, 255, 255, 255);
    gfx_round_rect(bx, by, bw, bh, 9.0f * scale, COLOR_ALPHA(play_bg, (int)(255 * a)));
    if (th->ink && th->ink->confirm_edge)
        gfx_ring(bx, by, bw, bh, 9.0f * scale, COLOR_ALPHA(th->ink->confirm_edge, (int)(255 * a)));
    float btn_x = cx - (14.0f * scale + ptw) * 0.5f;
    theme_button(th, btn_x + 5.5f * scale, by + bh * 0.5f, 5.5f * scale,
                 ui->confirm_circle ? BTN_CIRCLE : BTN_CROSS, 1,
                 with_alpha(LIGHT, a), with_alpha(DARK, a));
    text_draw(btn_x + 15.0f * scale, by + 17.0f * scale, 0.48f * scale, 1,
              with_alpha(play_fg, a), ALIGN_LEFT, plbl);
}

static void draw_launch_transition(Ui *ui)
{
    const Theme *th = theme_cur();
    float p = smooth(ui->launch);
    float fade = 1.0f - smooth(p * 2.2f);
    float w = lerpf(300.0f, SCREEN_W, p), h = lerpf(160.0f, SCREEN_H, p);
    float x = (SCREEN_W - w) * 0.5f, y = (SCREEN_H - h) * 0.5f;
    float r = 10.0f * (1.0f - p);
    float cx = SCREEN_W * 0.5f;
    int idx = ui_selected(ui);
    int has_bg = ui->bg_cur && ui->bg_index == idx;
    u32 panel = th->ink ? th->ink->panel : RGBA(20, 25, 35, 255);
    u32 main_text = has_bg ? THEME_INK(th, text_inverse, TEXT_MAIN) : THEME_INK(th, text, TEXT_MAIN);

    gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(110.0f * (1.0f - p))));
    gfx_round_rect(x, y, w, h, r, panel);
    if (has_bg) {
        draw_rounded_tex(ui->bg_cur, x, y, w, h, r, RGBA(255, 255, 255, 255));
        if (p < 1.0f)
            gfx_round_rect(x, y, w, h, r, RGBA(8, 11, 19, (int)(135.0f * (1.0f - p))));
    }

    if (fade > 0.01f) {
        IconSlot *slot = loader_icon(idx);
        float icon_w = lerpf(78.0f, 120.0f, p), icon_h = lerpf(43.0f, 67.0f, p);
        float icon_x = cx - icon_w * 0.5f, icon_y = y + 14.0f * (1.0f - p);
        if (slot && slot->state == SLOT_READY && slot->tex) {
            gfx_round_rect(icon_x - 3.0f, icon_y - 3.0f, icon_w + 6.0f, icon_h + 6.0f, 8.0f * (1.0f - p),
                           RGBA(8, 11, 19, (int)(130.0f * fade)));
            gfx_tex(slot->tex, icon_x, icon_y, icon_w, icon_h, RGBA(255, 255, 255, (int)(255.0f * fade)));
        }
        if (idx >= 0) {
            char item_name[96] = "";
            text_ellipsis(item_name, sizeof(item_name), ui->list->items[idx].title, 0.60f, 272.0f);
            float text_y = y + 76.0f * (1.0f - p);
            text_draw(cx, text_y, 0.60f, 1, with_alpha(main_text, fade), ALIGN_CENTER, item_name);
        }
        text_draw(cx, y + 96.0f * (1.0f - p), 0.52f, 0,
                  with_alpha(main_text, fade), ALIGN_CENTER, L(S_LAUNCH_CONFIRM));
        float button_w = lerpf(92.0f, 112.0f, p), button_h = lerpf(25.0f, 32.0f, p);
        float button_y = y + 111.0f * (1.0f - p);
        gfx_round_rect(cx - button_w * 0.5f, button_y, button_w, button_h, 9.0f * (1.0f - p),
                       RGBA(24, 130, 74, (int)(255.0f * fade)));
        text_draw(cx, button_y + button_h * 0.70f, 0.48f, 1,
                  with_alpha(RGBA(255, 255, 255, 255), fade), ALIGN_CENTER, L(S_PLAY));
    }
}

void ui_draw(Ui *ui)
{
    const Theme *th = theme_cur();
    gfx_begin(THEME_INK(th, panel_alt, CLEAR_COLOR));
    if (ui->video_player) {
        static const UiInput none = { 0, 0, 128, 128 };
        UiInput input = ui->video_player_input_pending ? ui->video_player_input : none;
        float dt = ui->video_player_input_pending ? ui->video_player_dt : 1.0f / 60.0f;
        ui->video_player_input_pending = 0;
        if (ui->video_player_skip_input) {
            input = none;
            ui->video_player_skip_input = 0;
        }
        if (videoplay_update(ui->video_player, input.pressed, input.held, input.lx, input.ly, dt))
            ui_video_player_close(ui);
        if (ui->video_player) {
            videoplay_draw(ui->video_player);
            osd_draw();
            gfx_end();
            return;
        }
    }
    draw_background(ui);
    /* Dämpar bakgrundsbild i Bibliotek/Musik för läsbarhet ovanpå rutnät/låtlista. */
    if (ui->tab == TAB_LIBRARY && (g_wallpaper[0] || ui->bg_cur || ui->bg_old))
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(9, 13, 19, g_wallpaper[0] && !ui->bg_cur ? 115 : 85));
    else if (ui->tab == TAB_MUSIC && g_wallpaper[0])
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(9, 13, 19, 115));
    else if ((ui->tab == TAB_PICTURES || ui->tab == TAB_VIDEO || ui->tab == TAB_SEARCH) && (!th->ink || th->ink->dark || g_wallpaper[0]))
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(8, 8, 12, 150));
    draw_top_bar(ui);
    ui_draw_footer_bar(ui->intro * (ui->launch < 0 ? 1.0f : 1.0f - smooth(ui->launch * 2.0f)));
    if (ui->tab == TAB_MEDIA) {
        draw_media_row(ui);
    } else if (ui->tab == TAB_MUSIC) {
        draw_music(ui);
    } else if (ui->tab == TAB_PICTURES) {
        draw_pictures(ui);
    } else if (ui->tab == TAB_VIDEO) {
        draw_videos(ui);
    } else if (ui->tab == TAB_SEARCH) {
        draw_search(ui);
    } else if (view(ui)->count && ui->tab == TAB_LIBRARY) {
        draw_library(ui);
    } else if (view(ui)->count) {
        if (ui->tab == TAB_GAMES || ui->tab == TAB_APPS)
            draw_games_redesign(ui);
        else {
            draw_row(ui);
            draw_details(ui);
        }
    } else {
        draw_empty(ui);
    }
    draw_hints(ui);
    if (ui->tab == TAB_PICTURES && ui->pic_viewing)
        draw_pic_fullscreen(ui);
    if (ui->tab == TAB_VIDEO && ui->vid_viewing)
        draw_vid_fullscreen(ui);
    if (ui->tab == TAB_GAMES || ui->tab == TAB_APPS || ui->tab == TAB_LIBRARY)
        draw_menu(ui);
    draw_categories(ui);
    draw_cc(ui);
    draw_qs(ui);
    draw_toast(ui);
    if (ui->umd_video_confirm) {
        char lines[7][96] = {{0}};
        int n = text_wrap(L(S_UMD_VIDEO_CONFIRM), 0.5f, 226.0f, lines, 7);
        const char *labels[2] = { L(S_UMD_VIDEO_CONTINUE), L(S_UMD_VIDEO_CANCEL) };
        const u32 colors[2] = { POPUP_TEXT, POPUP_TEXT };
        popup_dim(1.0f);
        popup_ask((const char (*)[96])lines, n, 15.0f, NULL, labels, colors, 2,
                  ui->umd_video_confirm_sel, 1.0f);
    } else if (ui->del_open)
        draw_delete_confirm(ui);
    else if (ui->launch_confirm)
        draw_launch_confirm(ui);
    else if (ui->launch_from_popup && ui->launch >= 0)
        draw_launch_transition(ui);
    osd_draw();

    /* in- och uttoning från/till svart */
    float black = 1 - ui->intro;
    if (ui->launch > 0)
        black = fmaxf(black, clampf((ui->launch - 0.35f) / 0.65f, 0, 1));
    if (ui->cc_leave > 0) /* Control Center: ut till svart innan USB, filer, viloläge … */
        black = fmaxf(black, smooth(ui->cc_leave));
    if (black > 0)
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(255 * black)));
    gfx_end();
}

/* [medhatk] Initialize/reset all Standby Screen state before entering standby_mode() */
void ui_standby_open(Ui *ui)
{
    ui->sb_time = 0;
    ui->sb_leave = 0;
    ui->sb_power_open = 0;
    ui->sb_power_sel = 0;
    ui->sb_confirm = 0;
    ui->sb_confirm_time = 0;
    ui->sb_power_anim = 0;
    ui->sb_step_dir = 0;
    ui->sb_step_time = 0;
    ui->sb_sleep_preset = 0;
    ui->sb_sleep_timer = 0;
    ui->sb_idle = 0;
    ui->sb_hint_alpha = 1.0f;
    ui->seek_dir = 0;
    ui->seeking = 0;
    ui->seek_show = 0;
}

static int standby_tick_sleep_timer(Ui *ui, float dt)
{
    if (ui->sb_sleep_timer <= 0.0f)
        return 0;
    ui->sb_sleep_timer -= dt;
    if (ui->sb_sleep_timer <= 0.0f) {
        ui->sb_sleep_timer = 0.0f;
        ui->sb_sleep_preset = 0;
        if (music_state() == MUSIC_PLAYING)
            music_toggle_pause();
        return 1;
    }
    return 0;
}

/* [medhatk] Process input & animations in Standby Screen:
 * - Only HOME unlocks (SB_UNLOCK); Triangle toggles the Power panel (Screen Off / Sleep / Shut down / Sleep Timer).
 * - Confirm plays/pauses music; Left/Right short-tap skips tracks, hold seeks; Square toggles Shuffle.
 * - Up/Down adjusts system volume; L/R adjusts screen brightness; SELECT enters Pocket Screen-Off mode. */
int ui_standby_update(Ui *ui, const UiInput *in, float dt)
{
    float anim_mul = g_reduce_motion ? 3.5f : 1.0f;
    ui->time += dt;
    ui->sb_time += dt;
    ui->sb_power_anim = clampf(ui->sb_power_anim + (ui->sb_power_open ? 7.0f : -8.0f) * anim_mul * dt, 0, 1);
    if (ui->toast_time > 0)
        ui->toast_time -= dt;
    if (ui->seek_show > 0)
        ui->seek_show -= dt;
    if (ui->sb_step_time > 0) {
        ui->sb_step_time -= dt;
        if (ui->sb_step_time <= 0)
            ui->sb_step_dir = 0;
    }
    media_poll(ui);
    update_cover(ui, dt);
    if (music_needs_cjk())
        font_ensure_cjk();

    if (standby_tick_sleep_timer(ui, dt))
        return SB_SLEEP;

    /* Auto-hide bottom hint bar after 5s of inactivity; fade back in on any button/stick activity */
    {
        int sb_active = (in->held & ~PSP_CTRL_HOLD) || in->pressed ||
                        in->lx < 60 || in->lx > 196 || in->ly < 60 || in->ly > 196;
        if (sb_active || ui->sb_power_open)
            ui->sb_idle = 0.0f;
        else
            ui->sb_idle += dt;
        float target = ui->sb_idle >= 5.0f ? 0.0f : 1.0f;
        if (target > ui->sb_hint_alpha)
            ui->sb_hint_alpha = clampf(ui->sb_hint_alpha + dt * 6.0f * anim_mul, 0.0f, 1.0f);
        else if (target < ui->sb_hint_alpha)
            ui->sb_hint_alpha = clampf(ui->sb_hint_alpha - dt * 1.5f * anim_mul, 0.0f, 1.0f);
    }

    if (ui->sb_confirm) {
        ui->sb_confirm_time += dt;
        if (ui->sb_confirm_time >= 3.0f) {
            ui->sb_confirm = 0;
            ui->sb_confirm_time = 0;
        }
    }

    /* [medhatk] 0.3s entry guard absorbs any lingering button press from Control Center */
    if (ui->sb_time < 0.3f)
        return SB_NONE;

    u32 unlock_mask = sys_home_available() ? PSP_CTRL_HOME : (PSP_CTRL_HOME | PSP_CTRL_START);
    if (in->pressed & unlock_mask) {
        ui->seek_dir = ui->seeking = 0;
        sound_play(SND_SIDE_OUT);
        return SB_UNLOCK;
    }

    u32 ok = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    u32 back = ui->confirm_circle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;

    /* [medhatk] Power overlay active: navigate between Screen Off (0), Sleep (1), Shut down (2), and Sleep Timer (3) */
    if (ui->sb_power_open) {
        ui->seek_dir = ui->seeking = 0;
        int move = step_input(ui, in, dt, 0);
        if (move) {
            ui->sb_power_sel = (ui->sb_power_sel + (move > 0 ? 1 : -1) + 4) % 4;
            ui->sb_confirm = 0;
            ui->sb_confirm_time = 0;
            sound_play(SND_MOVE);
        }
        if (in->pressed & (back | PSP_CTRL_TRIANGLE)) {
            ui->sb_power_open = 0;
            ui->sb_confirm = 0;
            ui->sb_confirm_time = 0;
            sound_play(SND_CLOSE);
        } else if (in->pressed & ok) {
            if (ui->sb_power_sel == 0) {
                ui->sb_power_open = 0;
                ui->sb_power_anim = 0;
                ui->sb_confirm = 0;
                ui->sb_confirm_time = 0;
                sound_play(SND_CLOSE);
                return SB_SCREEN_OFF;
            }
            if (ui->sb_power_sel == 1) {
                sound_play(SND_SELECT);
                return SB_SLEEP;
            }
            if (ui->sb_power_sel == 3) {
                static const int TIMER_MINS[4] = { 0, 15, 30, 60 };
                ui->sb_sleep_preset = (ui->sb_sleep_preset + 1) % 4;
                ui->sb_sleep_timer = (float)(TIMER_MINS[ui->sb_sleep_preset] * 60);
                sound_play(ui->sb_sleep_preset ? SND_TOGGLE : SND_TOGGLE_OFF);
                return SB_NONE;
            }
            if (!ui->sb_confirm) {
                ui->sb_confirm = 1;
                ui->sb_confirm_time = 0;
                sound_play(SND_MSG_TOAST);
            } else {
                sound_play(SND_SELECT);
                return SB_SHUTDOWN;
            }
        }
        return SB_NONE;
    }

    /* [medhatk] Main lock-screen shortcuts: SELECT = Screen Off, Triangle = Power menu,
     * Square = Shuffle, Up/Down = Volume, L/R = Brightness, OK = play/pause, Left/Right = skip/seek */
    if (in->pressed & PSP_CTRL_SELECT) {
        ui->seek_dir = ui->seeking = 0;
        sound_play(SND_CLOSE);
        return SB_SCREEN_OFF;
    } else if (in->pressed & PSP_CTRL_TRIANGLE) {
        ui->seek_dir = ui->seeking = 0;
        ui->sb_power_open = 1;
        ui->sb_power_sel = 1; /* center: Sleep (Left = Screen Off, Right = Shut down) */
        ui->sb_confirm = 0;
        ui->sb_confirm_time = 0;
        sound_play(SND_OPEN);
        return SB_NONE;
    }

    if (in->pressed & PSP_CTRL_SQUARE) {
        g_shuffle ^= 1;
        config_save(g_data_dir);
        ui_toast(ui, L(g_shuffle ? S_SHUFFLE_ON : S_SHUFFLE_OFF));
        sound_play(g_shuffle ? SND_TOGGLE : SND_TOGGLE_OFF);
    }

    /* Up/Down adjusts system volume (0..30); osd_update() displays the volume bar automatically */
    {
        UiInput vert = *in;
        vert.held &= ~(PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
        vert.lx = 128;
        int vmove = step_input(ui, &vert, dt, 1);
        if (vmove == -2 || vmove == 2) {
            int vol = sys_volume();
            if (vol >= 0 && vol <= 30) {
                int nv = vol + (vmove < 0 ? 1 : -1);
                if (nv < 0) nv = 0;
                if (nv > 30) nv = 30;
                if (nv != vol)
                    sys_set_volume(nv);
            }
        }
    }

    /* L/R adjusts display brightness (0..3 -> 1..4) */
    if (in->pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) {
        int br = sys_brightness();
        if (br >= 0 && br <= 3) {
            int step = (in->pressed & PSP_CTRL_RTRIGGER) ? 1 : -1;
            int nb = br + step;
            if (nb < 0) nb = 0;
            if (nb > 3) nb = 3;
            if (nb != br) {
                int now = sys_set_brightness(nb);
                if (now >= 0)
                    nb = now;
                char msg[48];
                snprintf(msg, sizeof(msg), "%s: %d / 4", L(S_BRIGHTNESS), nb + 1);
                ui_toast(ui, msg);
                sound_play(step > 0 ? SND_SLIDER_UP : SND_SLIDER_DN);
            }
        }
    }

    int has_track = music_current() >= 0 && music_state() != MUSIC_STOPPED;
    if (in->pressed & ok) {
        if (has_track) {
            music_toggle_pause();
            sound_play(SND_MUSIC_ACT);
        } else if (music_count()) {
            int tidx = music_view_track(ui, ui->music_sel);
            music_play(tidx >= 0 ? tidx : 0);
            sound_play(SND_MUSIC_ACT);
        } else {
            sound_play(SND_ERROR);
        }
    }

    /* Left/Right: short press skips prev/next track, hold scrubs (seek) just like Music tab */
    int dir = (in->held & PSP_CTRL_RIGHT) ? 1 : (in->held & PSP_CTRL_LEFT) ? -1 : 0;
    if (dir && has_track) {
        if (dir != ui->seek_dir) {
            ui->seek_dir = dir;
            ui->seek_held = 0;
            ui->seeking = 0;
        }
        ui->seek_held += dt;
        float dur = music_duration();
        if (!ui->seeking && ui->seek_held >= SEEK_HOLD && dur > 0) {
            ui->seeking = 1;
            ui->seek_pos = music_elapsed();
        }
        if (ui->seeking) {
            float speed = ui->seek_held < 1.5f ? 8.0f : ui->seek_held < 3.0f ? 20.0f : 45.0f;
            ui->seek_pos = clampf(ui->seek_pos + dir * speed * dt, 0.0f, dur > 1.0f ? dur - 1.0f : 0.0f);
        }
    } else if (ui->seek_dir) {
        if (ui->seeking && has_track) {
            music_seek(ui->seek_pos);
            ui->seek_show = 0.5f;
        } else if (has_track) {
            if (ui->seek_dir > 0)
                music_next();
            else
                music_prev();
            ui->sb_step_dir = ui->seek_dir;
            ui->sb_step_time = 0.22f;
            sound_play(SND_MUSIC_ACT);
        }
        ui->seek_dir = 0;
        ui->seeking = 0;
    }
    return SB_NONE;
}

/* [medhatk] Pocket / Screen-Off mode inside Standby:
 * Keeps music playback, Sleep Timer countdown & blind controls active (OK = play/pause,
 * Left/Right/L/R = prev/next, Up/Down = volume) without waking the display;
 * returns SB_SLEEP if Sleep Timer expires, SB_UNLOCK to wake the display, or SB_NONE. */
int ui_standby_dark_update(Ui *ui, const UiInput *in, float dt)
{
    media_poll(ui);
    if (standby_tick_sleep_timer(ui, dt))
        return SB_SLEEP;
    if (in->pressed & (PSP_CTRL_HOME | PSP_CTRL_SELECT | PSP_CTRL_TRIANGLE | PSP_CTRL_START))
        return SB_UNLOCK;
    if (in->pressed & (PSP_CTRL_UP | PSP_CTRL_DOWN)) {
        int vol = sys_volume();
        if (vol >= 0 && vol <= 30) {
            int nv = vol + ((in->pressed & PSP_CTRL_UP) ? 1 : -1);
            if (nv < 0) nv = 0;
            if (nv > 30) nv = 30;
            if (nv != vol)
                sys_set_volume(nv);
        }
    }
    u32 ok = ui->confirm_circle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    if (in->pressed & ok) {
        if (music_current() >= 0 && music_state() != MUSIC_STOPPED) {
            music_toggle_pause();
            sound_play(SND_MUSIC_ACT);
        } else if (music_count()) {
            int tidx = music_view_track(ui, ui->music_sel);
            music_play(tidx >= 0 ? tidx : 0);
            sound_play(SND_MUSIC_ACT);
        }
    } else if (music_current() >= 0) {
        if (in->pressed & (PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER)) {
            music_prev();
            sound_play(SND_MUSIC_ACT);
        } else if (in->pressed & (PSP_CTRL_RIGHT | PSP_CTRL_RTRIGGER)) {
            music_next();
            sound_play(SND_MUSIC_ACT);
        }
    }
    return SB_NONE;
}

static void draw_screen_off_glyph(float cx, float cy, u32 fg)
{
    /* Rounded display frame + stand + diagonal slash */
    gfx_ring(cx - 8.5f, cy - 6.5f, 17.0f, 11.5f, 2.2f, fg);
    gfx_rect(cx - 4.0f, cy + 6.5f, 8.0f, 1.5f, fg);
    float slash[4] = { cx - 7.0f, cy + 5.5f, cx + 7.0f, cy - 6.5f };
    u32 cols[2] = { fg, fg };
    gfx_stroke(slash, cols, 2, 1.8f);
}

static void draw_timer_glyph(float cx, float cy, float r, u32 fg)
{
    gfx_ring(cx - r, cy - r, r * 2.0f, r * 2.0f, r, fg);
    gfx_rect(cx - r * 0.36f, cy - r - 2.2f, r * 0.72f, 1.4f, fg);
    float hands[6] = { cx, cy - r * 0.55f, cx, cy, cx + r * 0.45f, cy + r * 0.15f };
    u32 cols[3] = { fg, fg, fg };
    gfx_stroke(hands, cols, 3, r > 6.0f ? 1.7f : 1.3f);
}

/* [medhatk] Render one Standby Screen frame using the active theme, custom wallpaper, or album cover art */
void ui_draw_standby(Ui *ui)
{
    const Theme *th = theme_cur();
    int cur = music_current(), mstate = music_state();
    const Track *tr = cur >= 0 ? music_track(cur) : NULL;
    int has_music = tr && mstate != MUSIC_STOPPED;
    int has_cover_bg = has_music && ui->cover && ui->cover_for == cur && ui->cover->w > 0 && ui->cover->h > 0;
    float cover_a = has_cover_bg ? smooth(ui->cover_fade) : 0.0f;
    float art_a = fmaxf(g_wallpaper[0] ? 1.0f : 0.0f, cover_a);

    gfx_begin(THEME_INK(th, panel_alt, CLEAR_COLOR));
    ui_draw_calm_backdrop(th, g_reduce_motion ? 0.0f : ui->time * 0.3f, ui->accent, 1);

    int anniv_emblem = !has_cover_bg && !g_wallpaper[0] && (th->deco == DECO_ANNIV || th->deco == DECO_ANNIV_DARK);
    if (anniv_emblem)
        gfx_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, COLOR_ALPHA(th->top, 105));

    /* Album cover ambient backdrop (center-cropped aspect-fill with soft dark scrim & vignette) */
    if (has_cover_bg && cover_a > 0.01f) {
        float tw = (float)ui->cover->w, th_px = (float)ui->cover->h;
        float sx = 0.0f, sy = 0.0f, sw = tw, sh = th_px;
        float scr_ar = (float)SCREEN_W / (float)SCREEN_H;
        float tex_ar = tw / th_px;
        if (tex_ar > scr_ar) {
            sw = th_px * scr_ar;
            sx = (tw - sw) * 0.5f;
        } else {
            sh = tw / scr_ar;
            sy = (th_px - sh) * 0.5f;
        }
        gfx_tex_sub(ui->cover, sx, sy, sw, sh, 0.0f, 0.0f, SCREEN_W, SCREEN_H,
                    RGBA(210, 210, 216, (int)(255 * cover_a)));
        gfx_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, RGBA(8, 11, 18, (int)(145 * cover_a)));
        gfx_gradient_v(0.0f, 0.0f, SCREEN_W, 96.0f, RGBA(4, 6, 12, (int)(135 * cover_a)), RGBA(4, 6, 12, 0));
        gfx_gradient_v(0.0f, 176.0f, SCREEN_W, SCREEN_H - 176.0f, RGBA(4, 6, 12, 0), RGBA(4, 6, 12, (int)(160 * cover_a)));
        gfx_gradient_h(0.0f, 0.0f, 240.0f, SCREEN_H, RGBA(4, 6, 12, (int)(70 * cover_a)), RGBA(4, 6, 12, 0));
    }

    u32 clk_col = ink_over_art(th, th->ink ? th->ink->text : TEXT_MAIN, TEXT_MAIN, art_a);
    u32 dim_col = ink_over_art(th, th->ink ? th->ink->text_dim : TEXT_DIM, TEXT_DIM, art_a);

    /* [medhatk] Cached battery status (polled once/sec) in the top-right corner */
    u32 now_us = sceKernelGetSystemTimeLow();
    static int s_sb_bat_init, s_sb_bat_exist, s_sb_bat_chg, s_sb_bat_lvl, s_sb_bat_mins;
    static u32 s_sb_bat_us;
    if (!s_sb_bat_init || (u32)(now_us - s_sb_bat_us) >= 1000000u) {
        s_sb_bat_exist = scePowerIsBatteryExist();
        s_sb_bat_chg = s_sb_bat_exist && scePowerIsBatteryCharging() > 0;
        s_sb_bat_lvl = s_sb_bat_exist ? scePowerGetBatteryLifePercent() : -1;
        s_sb_bat_mins = (g_battery == 2 && !s_sb_bat_chg) ? scePowerGetBatteryLifeTime() : -1;
        s_sb_bat_us = now_us;
        s_sb_bat_init = 1;
    }
    float bx = SCREEN_W - 36.0f;
    int charging = testrun_charging() >= 0 ? testrun_charging() : s_sb_bat_chg;
    int level = testrun_battery() >= 0 ? testrun_battery() : s_sb_bat_lvl;
    char bat_info[12] = "";
    if (level >= 0) {
        int mins = (g_battery == 2 && !charging) ? s_sb_bat_mins : -1;
        if (mins > 0)
            snprintf(bat_info, sizeof(bat_info), "%d:%02d", mins / 60, mins % 60);
        else
            snprintf(bat_info, sizeof(bat_info), "%d%%", level);
    }
    float iw = bat_info[0] ? text_width(0.58f, 0, bat_info) + 5.0f : 0.0f;
    if (bat_info[0])
        text_draw(bx - 5.0f, 24.0f, 0.58f, 0, with_alpha(dim_col, 0.95f), ALIGN_RIGHT, bat_info);
    draw_battery(bx, 15.0f, level, charging, ui->time, 0.95f, iw, th, art_a);

    /* Subtle breathing emerald glow along the top edge while plugged in and charging */
    float chg_pulse = g_reduce_motion ? 0.85f : (0.65f + 0.35f * sinf(ui->time * 1.8f));
    if (charging) {
        u32 chg_col = THEME_INK(th, ok, RGBA(76, 224, 138, 255));
        gfx_gradient_v(0.0f, 0.0f, SCREEN_W, 24.0f,
                       COLOR_ALPHA(chg_col, (int)(28 * chg_pulse)), COLOR_ALPHA(chg_col, 0));
    }

    /* Active Sleep Timer countdown badge in the top-left corner */
    if (ui->sb_sleep_timer > 0.0f) {
        int rem = (int)ceilf(ui->sb_sleep_timer);
        char tbuf[16];
        snprintf(tbuf, sizeof(tbuf), "%d:%02d", rem / 60, rem % 60);
        u32 tcol = with_alpha(THEME_INK(th, toggle_on, th->accent), 0.95f);
        draw_timer_glyph(MARGIN + 6.0f, 19.5f, 5.2f, tcol);
        text_draw(MARGIN + 16.0f, 24.0f, 0.56f, 0, with_alpha(dim_col, 0.95f), ALIGN_LEFT, tbuf);
    }

    const float music_card_w = 224.0f, music_card_h = 184.0f;
    const float music_card_x = SCREEN_W - 16.0f - music_card_w;
    const float music_card_y = 40.0f;
    const float clock_center_x = has_music ? (MARGIN + music_card_x - 16.0f) * 0.5f : SCREEN_W * 0.5f;

    /* [medhatk] Large centered digital clock (with blinking colon) + formatted date (respects DST & Date/Time format) */
    static u32 s_sb_shown, s_sb_clk_us;
    static int s_sb_clk_init;
    static pspTime s_sb_raw_t;
    static int s_sb_has_raw;
    if (!s_sb_clk_init || (u32)(now_us - s_sb_clk_us) >= 250000u) {
        s_sb_shown = dt_now();
        s_sb_has_raw = !s_sb_shown && sceRtcGetCurrentClockLocalTime(&s_sb_raw_t) == 0;
        s_sb_clk_us = now_us;
        s_sb_clk_init = 1;
    }
    if (s_sb_shown || s_sb_has_raw) {
        int hour = 0, minute = 0, second = 0;
        if (s_sb_shown) {
            dt_unpack(s_sb_shown, NULL, NULL, NULL, &hour, &minute, &second);
        } else {
            hour = s_sb_raw_t.hour % 24;
            minute = s_sb_raw_t.minute % 60;
            second = s_sb_raw_t.second % 60;
        }
        int is_12h = (g_dt_time == DT_TIME_12);

        char hh[4], mm[4], date[20] = "";
        const char *ampm = is_12h ? (hour < 12 ? "AM" : "PM") : "";
        if (is_12h)
            snprintf(hh, sizeof(hh), "%d", hour % 12 ? hour % 12 : 12);
        else
            snprintf(hh, sizeof(hh), "%02d", hour);
        snprintf(mm, sizeof(mm), "%02d", minute);

        float max_clk_w = has_music ? (music_card_x - 16.0f - MARGIN - 16.0f) : (SCREEN_W - 64.0f);
        float clk_sz = 1.8f, ampm_sz = 0.70f, ampm_gap = 6.0f;
        float hw, cw, mw, aw, total_w;
        for (;;) {
            hw = text_width(clk_sz, 0, hh);
            cw = text_width(clk_sz, 0, ":");
            mw = text_width(clk_sz, 0, mm);
            aw = is_12h ? text_width(ampm_sz, 0, ampm) : 0.0f;
            total_w = hw + cw + mw + (is_12h ? (ampm_gap + aw) : 0.0f);
            if (total_w <= max_clk_w || clk_sz <= 1.25f)
                break;
            clk_sz -= 0.05f;
            ampm_sz = 0.70f * (clk_sz / 1.8f);
            ampm_gap = 6.0f * (clk_sz / 1.8f);
        }
        float tx = clock_center_x - total_w * 0.5f;
        float cy = has_music ? 132.0f : (anniv_emblem ? 72.0f : 96.0f);

        text_draw(tx, cy, clk_sz, 0, clk_col, ALIGN_LEFT, hh);
        text_draw(tx + hw, cy, clk_sz, 0, with_alpha(clk_col, (second & 1) ? 0.45f : 1.0f), ALIGN_LEFT, ":");
        text_draw(tx + hw + cw, cy, clk_sz, 0, clk_col, ALIGN_LEFT, mm);
        if (is_12h)
            text_draw(tx + hw + cw + mw + ampm_gap, cy, ampm_sz, 0, with_alpha(clk_col, 0.80f), ALIGN_LEFT, ampm);

        if (s_sb_shown)
            dt_date_text(date, sizeof(date), s_sb_shown);
        else
            snprintf(date, sizeof(date), "%04u-%02u-%02u", s_sb_raw_t.year, s_sb_raw_t.month, s_sb_raw_t.day);
        text_draw(clock_center_x, cy + 21.0f, 0.60f, 0, dim_col, ALIGN_CENTER, date);
    }

    /* Calm charging progress bar + halo + status label below the date when charging */
    if (charging) {
        float cy = has_music ? 132.0f : (anniv_emblem ? 72.0f : 96.0f);
        float bar_w = has_music ? 116.0f : 148.0f;
        float bar_x = clock_center_x - bar_w * 0.5f;
        float bar_y = cy + 31.0f;
        u32 chg_col = THEME_INK(th, ok, RGBA(76, 224, 138, 255));
        u32 track = th->ink && !art_a ? COLOR_ALPHA(th->ink->panel_deep, 180) : RGBA(255, 255, 255, 38);
        gfx_round_rect(bar_x, bar_y, bar_w, 3.0f, 1.5f, track);
        float frac = level >= 0 ? clampf(level / 100.0f, 0.04f, 1.0f) : 1.0f;
        float fill_w = bar_w * frac;
        gfx_glow(bar_x, bar_y - 0.5f, fill_w, 4.0f, 5.0f, COLOR_ALPHA(chg_col, (int)(75 * chg_pulse)));
        gfx_round_rect(bar_x, bar_y, fill_w, 3.0f, 1.5f, COLOR_ALPHA(chg_col, 235));
        gfx_circle(bar_x + fill_w, bar_y + 1.5f, 2.2f, COLOR_ALPHA(chg_col, (int)(255 * chg_pulse)));

        char chg_txt[48];
        if (level >= 0)
            snprintf(chg_txt, sizeof(chg_txt), "%d%%  ·  %s", level, L(S_ABOUT_CHARGING));
        else
            snprintf(chg_txt, sizeof(chg_txt), "%s", L(S_ABOUT_CHARGING));
        float csz = text_fit(0.50f, 0.38f, 0, bar_w + 36.0f, chg_txt);
        text_draw(clock_center_x, bar_y + 15.0f, csz, 0, COLOR_ALPHA(chg_col, 225), ALIGN_CENTER, chg_txt);
    }

    /* [medhatk] Now Playing card on the right, leaving the clock and date a clear column on the left. */
    u32 card_top, card_bot;
    cc_colors(&card_top, &card_bot);
    if (has_music) {
        const float pw = music_card_w, ph = music_card_h;
        const float px = music_card_x, py = music_card_y;
        u32 panel_bg = th->ink      ? COLOR_ALPHA(th->ink->panel, 226)
                     : g_theme == 0 ? RGBA(18, 24, 34, 238)
                                    : with_alpha(th->card, 0.90f);
        gfx_glow(px, py + 2.0f, pw, ph, 8.0f, RGBA(0, 0, 0, 120));
        if (!(th->ink && th->ink->no_glow)) {
            gfx_glow(px + 8.0f, py + 6.0f, pw - 16.0f, ph - 12.0f, 14.0f,
                     COLOR_ALPHA(theme_toggle_on(th), 24));
        }
        gfx_round_rect(px, py, pw, ph, 10.0f, panel_bg);

        /* Shuffle indicator in the top-right corner of the Standby music card */
        u32 shuf_on = th->ink ? (th->ink->switch_on ? th->ink->ok : th->ink->sym[THEME_SYM_CROSS]) : th->accent;
        u32 shuf_off = th->ink ? COLOR_ALPHA(th->ink->text_muted, 150) : RGBA(140, 152, 172, 75);
        draw_shuffle(px + pw - 18.0f, py + 15.0f, g_shuffle ? shuf_on : shuf_off);

        /* [medhatk] Larger album cover thumbnail with note-icon fallback */
        float as = 92.0f, ax = px + (pw - as) * 0.5f, ay = py + 9.0f;
        unsigned h = (unsigned)cur * 2654435761u;
        int r0 = 60 + (h >> 8) % 120, g0 = 60 + (h >> 16) % 110, b0 = 90 + (h >> 24) % 140;
        gfx_glow(ax, ay + 2.0f, as, as, 6.0f, RGBA(0, 0, 0, 110));
        gfx_round_rect(ax, ay, as, as, 7.0f, RGBA(r0, g0, b0, 255));
        gfx_gradient_v(ax + 3.0f, ay + as * 0.5f, as - 6.0f, as * 0.5f - 3.0f,
                       RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 65));
        draw_note(ax + as * 0.5f, ay + as * 0.5f, 32.0f, RGBA(255, 255, 255, 230));
        if (ui->cover && ui->cover_for == cur)
            gfx_tex(ui->cover, ax, ay, as, as, RGBA(255, 255, 255, (int)(255 * smooth(ui->cover_fade))));

        /* [medhatk] Cache ellipsized track title & artist until track, music list, or language changes */
        static char title[96], artist[64];
        static int text_for = -2, text_gen = -1;
        static const char *text_lang;
        if (text_for != cur || text_gen != music_generation() || text_lang != L(S_UNKNOWN_ARTIST)) {
            text_ellipsis(title, sizeof(title), tr->title, 0.54f, pw - 20.0f);
            text_ellipsis(artist, sizeof(artist), tr->artist[0] ? tr->artist : L(S_UNKNOWN_ARTIST), 0.43f,
                          pw - 20.0f);
            text_for = cur;
            text_gen = music_generation();
            text_lang = L(S_UNKNOWN_ARTIST);
        }
        text_draw(px + pw * 0.5f, ay + as + 13.0f, 0.54f, 0, THEME_INK(th, text, TEXT_MAIN), ALIGN_CENTER, title);
        text_draw(px + pw * 0.5f, ay + as + 25.0f, 0.43f, 0,
                  th->ink ? COLOR_ALPHA(th->ink->text_dim, 245) : RGBA(148, 163, 184, 235), ALIGN_CENTER, artist);

        /* [medhatk] Playback progress bar (with seek preview), timestamps, and [prev] [play/pause] [next] controls */
        int seek = ui->seeking || ui->seek_show > 0;
        float el = seek ? ui->seek_pos : music_elapsed(), du = music_duration();
        float pbw = pw - 24.0f, pbx = px + 12.0f, pby = py + ph - 46.0f;
        gfx_round_rect(pbx, pby, pbw, 2.5f, 1.25f,
                       th->ink ? COLOR_ALPHA(th->ink->panel_deep, 240) : RGBA(44, 56, 74, 220));
        if (du > 0.0f) {
            float fw = fmaxf(2.5f, pbw * clampf(el / du, 0.0f, 1.0f));
            u32 bar = THEME_INK(th, toggle_on, th->accent);
            gfx_round_rect(pbx, pby, fw, 2.5f, 1.25f, with_alpha(bar, 0.96f));
            gfx_circle(pbx + fw, pby + 1.25f, ui->seeking ? 3.8f : 2.5f, with_alpha(bar, 1.0f));
        }
        char e[12], d[12];
        format_time(e, sizeof(e), el);
        format_time(d, sizeof(d), du);
        u32 ts_col = th->ink ? COLOR_ALPHA(th->ink->text_dim, 240) : RGBA(140, 152, 172, 235);
        text_draw(pbx, pby + 11.0f, 0.42f, 0, ts_col, ALIGN_LEFT, e);
        if (du > 0.0f)
            text_draw(pbx + pbw, pby + 11.0f, 0.42f, 0, ts_col, ALIGN_RIGHT, d);

        float ctx = px + pw * 0.5f, cty = py + ph - 17.0f;
        int prev_hi = (ui->seeking && ui->seek_dir < 0) || (ui->sb_step_time > 0 && ui->sb_step_dir < 0);
        int next_hi = (ui->seeking && ui->seek_dir > 0) || (ui->sb_step_time > 0 && ui->sb_step_dir > 0);
        draw_transport_step(ctx - 32.0f, cty, -1, prev_hi, 1.0f);
        gfx_circle(ctx, cty, 9.5f, with_alpha(THEME_INK(th, pill_fill, LIGHT), 0.96f));
        u32 glyph_fg = THEME_INK(th, pill_ink, DARK);
        if (ui->seeking)
            draw_seek_glyph(ctx, cty, 5.0f, ui->seek_dir, glyph_fg);
        else
            draw_play_glyph(ctx, cty, 5.6f, mstate == MUSIC_PLAYING, glyph_fg);
        draw_transport_step(ctx + 32.0f, cty, 1, next_hi, 1.0f);
    }

    /* [medhatk] Bottom hint bar: left SELECT Screen Off + centered HOME unlock + right Triangle Power (auto-hides after 5s idle) */
    if (ui->sb_hint_alpha > 0.01f) {
        float ha = smooth(ui->sb_hint_alpha);
        float hy = 252.0f;
        u32 hc = with_alpha(dim_col, 0.95f * ha);

        const char *scr = L(S_SCREEN_OFF);
        float ssz = text_fit(0.50f, 0.36f, 0, 96.0f, scr);
        float sx = MARGIN;
        sx += key_cap(sx, hy, "SELECT", 0.95f * ha) + 5.0f;
        text_draw(sx, hy + 4.0f, ssz, 0, hc, ALIGN_LEFT, scr);
        float left_end = sx + text_width(ssz, 0, scr) + 10.0f;

        const char *pwr = L(S_POWER);
        float pw = text_width(0.52f, 0, pwr);
        float pwr_x = SCREEN_W - MARGIN - pw;
        theme_button(th, pwr_x - 10.5f, hy, 6.0f, BTN_TRIANGLE, art_a > 0.3f,
                     with_alpha(LIGHT, 0.88f * ha), with_alpha(DARK, 0.95f * ha));
        text_draw(pwr_x, hy + 4.0f, 0.52f, 0, hc, ALIGN_LEFT, pwr);
        float right_start = pwr_x - 22.0f;

        const char *unlock = L(S_STANDBY_UNLOCK);
        int has_home = sys_home_available();
        float cap_w = has_home ? 15.0f : (text_width(0.46f, 0, "START") + 11.0f + 5.0f);
        float avail_w = right_start - left_end - cap_w - 4.0f;
        if (avail_w < 70.0f)
            avail_w = 70.0f;
        float usz = text_fit(0.54f, 0.38f, 0, avail_w, unlock);
        float uw = text_width(usz, 0, unlock);
        float ux = SCREEN_W * 0.5f - (cap_w + uw) * 0.5f;
        if (ux + cap_w + uw > right_start)
            ux = right_start - (cap_w + uw);
        if (ux < left_end)
            ux = left_end;
        if (has_home) {
            /* [medhatk] PlayStation logo glyph from Figma representing the PSP HOME/PS button */
            draw_icon(ICON_PS_LOGO, &s_ps_logo_tex, ux + 6.5f, hy, hc);
            text_draw(ux + 15.0f, hy + 4.0f, usz, 0, hc, ALIGN_LEFT, unlock);
        } else {
            ux += key_cap(ux, hy, "START", 0.95f * ha) + 5.0f;
            text_draw(ux, hy + 4.0f, usz, 0, hc, ALIGN_LEFT, unlock);
        }
    }

    /* [medhatk] Slide-up Power overlay (Screen Off / Sleep / Shut down / Sleep Timer) when Triangle is toggled */
    if (ui->sb_power_anim > 0.01f) {
        float pa = smooth(ui->sb_power_anim);
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(95 * pa)));
        const float pan_w = 276.0f, pan_h = 76.0f;
        float pan_x = (SCREEN_W - pan_w) * 0.5f;
        float pan_y = 236.0f - pan_h + (g_reduce_motion ? 0.0f : (1.0f - pa) * 10.0f);
        gfx_glow(pan_x, pan_y, pan_w, pan_h, 10.0f, RGBA(0, 0, 0, (int)(150 * pa)));
        gfx_round_rect(pan_x, pan_y, pan_w, pan_h, 14.0f, with_alpha(card_top, 0.97f * pa));

        float cx_mid = pan_x + pan_w * 0.5f;
        float cx[4] = { cx_mid - 84.0f, cx_mid - 28.0f, cx_mid + 28.0f, cx_mid + 84.0f };
        float iy = pan_y + 49.0f;
        int sel = ui->sb_power_sel >= 0 && ui->sb_power_sel < 4 ? ui->sb_power_sel : 1;
        u32 sel_bg = THEME_INK(th, sel_fill, LIGHT);
        u32 sel_fg = THEME_INK(th, sel_ink, DARK);
        u32 idle_fg = THEME_INK(th, text_inverse, LIGHT);
        u32 timer_active = THEME_INK(th, toggle_on, th->accent);
        int sb_conf_kind = !ui->sb_confirm ? THEME_ACT_NEUTRAL
                         : (sel == 2)      ? THEME_ACT_DANGER
                                           : THEME_ACT_WARN;
        u32 tile_bg = sel_bg;
        u32 tile_fg = sel_fg;
        if (ui->sb_confirm && theme_has_semantic_actions(th)) {
            theme_action_box(th, cx[sel] - 20.0f, iy - 20.0f, 40.0f, 40.0f, 10.0f, sb_conf_kind, 1, sel_bg, 0, pa);
            tile_bg = (sb_conf_kind == THEME_ACT_DANGER) ? th->ink->danger_fill : th->ink->warn_fill;
            tile_fg = theme_action_ink(th, sb_conf_kind, 1, sel_fg, idle_fg);
        } else {
            theme_sel_box(th, cx[sel] - 20.0f, iy - 20.0f, 40.0f, 40.0f, 10.0f, with_alpha(sel_bg, pa));
        }

        draw_screen_off_glyph(cx[0], iy, with_alpha(sel == 0 ? tile_fg : idle_fg, pa));
        draw_cc_glyph(CC_SLEEP, cx[1], iy, with_alpha(sel == 1 ? tile_fg : idle_fg, pa),
                      with_alpha(sel == 1 ? tile_bg : card_top, pa));
        draw_cc_glyph(CC_OFF, cx[2], iy, with_alpha(sel == 2 ? tile_fg : idle_fg, pa),
                      with_alpha(sel == 2 ? tile_bg : card_top, pa));
        draw_timer_glyph(cx[3], iy + 0.5f, 7.5f,
                         with_alpha(sel == 3 ? tile_fg : (ui->sb_sleep_timer > 0.0f ? timer_active : idle_fg), pa));

        char tlbl[64];
        const char *lbl;
        if (ui->sb_confirm) {
            lbl = L(S_CONFIRM);
        } else if (sel == 0) {
            lbl = L(S_SCREEN_OFF);
        } else if (sel == 1) {
            lbl = L(S_SLEEP);
        } else if (sel == 2) {
            lbl = L(S_SHUTDOWN);
        } else {
            if (ui->sb_sleep_timer > 0.0f) {
                int rem = (int)ceilf(ui->sb_sleep_timer);
                snprintf(tlbl, sizeof(tlbl), "%s: %d:%02d", L(S_SLEEP_TIMER), rem / 60, rem % 60);
            } else {
                snprintf(tlbl, sizeof(tlbl), "%s: %s", L(S_SLEEP_TIMER), L(S_OFF));
            }
            lbl = tlbl;
        }
        float lsz = text_fit(0.56f, 0.40f, 0, pan_w - 20.0f, lbl);
        u32 lbl_col = THEME_INK(th, text_inverse, TEXT_MAIN);
        if (ui->sb_confirm && theme_has_semantic_actions(th))
            lbl_col = (sb_conf_kind == THEME_ACT_DANGER) ? th->ink->err : th->ink->warn;
        text_draw(cx_mid, pan_y + 20.0f, lsz, 0,
                  with_alpha(lbl_col, pa), ALIGN_CENTER, lbl);
    }

    /* [medhatk] Keep toasts, volume & screenshot OSD functional on top of Standby Screen, then apply entry/exit fade */
    draw_toast(ui);
    osd_draw();

    float fade_in = g_reduce_motion ? 0.08f : 0.25f;
    float black = 1.0f - clampf(ui->sb_time / fade_in, 0.0f, 1.0f);
    if (ui->sb_leave > 0.0f)
        black = fmaxf(black, smooth(ui->sb_leave));
    if (black > 0.0f)
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, (int)(255 * black)));
    gfx_end();
}
