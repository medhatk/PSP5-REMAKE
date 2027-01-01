/* psp5 – made by 08Weber */
/* PLUGINS.TXT: "runlevel, sökväg, on|off" per rad. Vi behåller filen rad för rad
 * och ändrar bara det sista fältet på de rader man slår av/på. */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "plugins.h"
#include "system.h"

#define MAX_FILES 3
#define MAX_PLUGIN_FILE_BYTES (256 * 1024)
#define LINE_LEN 192

typedef struct {
    char path[160];
    char **lines;
    int count;
    int cap;
    int dirty;
    int truncated;
} PluginFile;

static PluginFile s_files[MAX_FILES];
static int s_file_count;
static Plugin s_plugins[MAX_PLUGINS];
static int s_count;

static void free_file(PluginFile *f)
{
    for (int i = 0; i < f->count; i++)
        free(f->lines[i]);
    free(f->lines);
    f->lines = NULL;
    f->count = f->cap = f->dirty = f->truncated = 0;
}

static void free_all_files(void)
{
    for (int i = 0; i < s_file_count; i++)
        free_file(&s_files[i]);
    s_file_count = 0;
}

static int file_push_line(PluginFile *f, const char *s, int len)
{
    if (f->count == f->cap) {
        int ncap = f->cap ? f->cap * 2 : 32;
        char **grown = realloc(f->lines, (size_t)ncap * sizeof(*grown));
        if (!grown) {
            f->truncated = 1;
            return 0;
        }
        f->lines = grown;
        f->cap = ncap;
    }
    char *copy = malloc((size_t)len + 1u);
    if (!copy) {
        f->truncated = 1;
        return 0;
    }
    if (len > 0)
        memcpy(copy, s, (size_t)len);
    copy[len] = 0;
    f->lines[f->count++] = copy;
    return 1;
}

static int write_all(SceUID fd, const void *data, int len)
{
    const unsigned char *p = data;
    int off = 0;
    while (off < len) {
        int wr = sceIoWrite(fd, p + off, len - off);
        if (wr <= 0)
            return 0;
        off += wr;
    }
    return 1;
}

static int atomic_write_file(const char *path, const void *data, int len)
{
    char tmp[224], bak[224];
    int nt = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int nb = snprintf(bak, sizeof(bak), "%s.bak", path);
    if (nt < 0 || nt >= (int)sizeof(tmp) || nb < 0 || nb >= (int)sizeof(bak))
        return 0;

    SceUID fd = sceIoOpen(tmp, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0)
        return 0;
    int ok = write_all(fd, data, len);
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

static char *trim(char *s)
{
    while (isspace((unsigned char)*s))
        s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

static void parse_line(int file, int line)
{
    char tmp[LINE_LEN], *save = NULL, *parts[4] = { 0 };
    int n = 0;
    snprintf(tmp, sizeof(tmp), "%s", s_files[file].lines[line]);
    char *t = trim(tmp);
    if (!*t || t[0] == '#' || t[0] == ';' || (t[0] == '/' && t[1] == '/') || s_count >= MAX_PLUGINS)
        return;
    for (char *p = strtok_r(t, ",", &save); p && n < 4; p = strtok_r(NULL, ",", &save))
        parts[n++] = trim(p);
    if (n != 3)
        return;

    Plugin *pl = &s_plugins[s_count++];
    const char *base = strrchr(parts[1], '/');
    snprintf(pl->name, sizeof(pl->name), "%s", base ? base + 1 : parts[1]);
    snprintf(pl->where, sizeof(pl->where), "%s", parts[0]);
    pl->on = !strcasecmp(parts[2], "on") || !strcmp(parts[2], "1") || !strcasecmp(parts[2], "enabled") ||
             !strcasecmp(parts[2], "true");
    pl->file = file;
    pl->line = line;
}

static void load_file(const char *path)
{
    if (s_file_count >= MAX_FILES)
        return;
    for (int i = 0; i < s_file_count; i++)
        if (!strcasecmp(s_files[i].path, path))
            return;
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return;
    int size = sceIoLseek32(fd, 0, PSP_SEEK_END);
    if (size < 0 || size > MAX_PLUGIN_FILE_BYTES || sceIoLseek32(fd, 0, PSP_SEEK_SET) != 0) {
        sceIoClose(fd);
        return;
    }
    char *buf = malloc((size_t)size + 1u);
    if (!buf) {
        sceIoClose(fd);
        return;
    }
    int len = 0;
    while (len < size) {
        int r = sceIoRead(fd, buf + len, size - len);
        if (r <= 0)
            break;
        len += r;
    }
    sceIoClose(fd);
    buf[len] = 0;

    PluginFile *f = &s_files[s_file_count];
    memset(f, 0, sizeof(*f));
    snprintf(f->path, sizeof(f->path), "%s", path);
    if (len != size)
        f->truncated = 1;
    /* behåll alla rader, även tomma, så att filen skrivs tillbaka likadan */
    char *p = buf;
    while (*p) {
        char *nl = strchr(p, '\n');
        int l = nl ? (int)(nl - p) : (int)strlen(p);
        if (l > 0 && p[l - 1] == '\r')
            l--;
        if (!file_push_line(f, p, l))
            break;
        if (!nl)
            break;
        p = nl + 1;
    }
    free(buf);
    int file = s_file_count++;
    for (int i = 0; i < f->count; i++)
        parse_line(file, i);
}

int plugins_load(const char *ark_dir)
{
    char path[200];
    free_all_files();
    s_count = 0;
    snprintf(path, sizeof(path), "%sPLUGINS.TXT", ark_dir);
    load_file(path);
    /* Läs även både ms0:/SEPLUGINS och ef0:/SEPLUGINS (PSP Go, issue #21).
     * load_file hoppar över dubbletter om ark_dir redan är SEPLUGINS. */
    if (!sys_ms_is_ef())
        load_file("ms0:/SEPLUGINS/PLUGINS.TXT");
    load_file("ef0:/SEPLUGINS/PLUGINS.TXT");
    return s_count;
}

int plugins_count(void)
{
    return s_count;
}

Plugin *plugins_get(int i)
{
    return i >= 0 && i < s_count ? &s_plugins[i] : NULL;
}

/* Byter det sista fältet på raden till on/off. */
static void apply(const Plugin *pl)
{
    PluginFile *f = &s_files[pl->file];
    char *line = f->lines[pl->line];
    char *comma = strrchr(line, ',');
    if (!comma)
        return;
    const char *want = pl->on ? "on" : "off";
    char cur[16];
    snprintf(cur, sizeof(cur), "%s", comma + 1);
    if (!strcasecmp(trim(cur), want))
        return;
    size_t prefix = (size_t)(comma - line);
    size_t nlen = prefix + 2u + strlen(want);
    char *nl = malloc(nlen + 1u);
    if (!nl)
        return;
    memcpy(nl, line, prefix);
    snprintf(nl + prefix, nlen - prefix + 1u, ", %s", want);
    free(line);
    f->lines[pl->line] = nl;
    f->dirty = 1;
}

int plugins_save(void)
{
    int ok = 1;
    for (int i = 0; i < s_count; i++)
        apply(&s_plugins[i]);
    for (int i = 0; i < s_file_count; i++) {
        PluginFile *f = &s_files[i];
        if (!f->dirty)
            continue;
        if (f->truncated) {
            ok = 0;
            continue;
        }
        size_t total = 0;
        for (int l = 0; l < f->count; l++) {
            size_t ll = strlen(f->lines[l]);
            total += ll;
            if (l < f->count - 1 || ll > 0)
                total += 1u;
        }
        char *out = malloc(total ? total : 1u);
        if (!out) {
            ok = 0;
            continue;
        }
        size_t pos = 0;
        for (int l = 0; l < f->count; l++) {
            size_t ll = strlen(f->lines[l]);
            if (ll > 0) {
                memcpy(out + pos, f->lines[l], ll);
                pos += ll;
            }
            if (l < f->count - 1 || ll > 0)
                out[pos++] = '\n';
        }
        if (atomic_write_file(f->path, out, (int)pos))
            f->dirty = 0;
        else
            ok = 0;
        free(out);
    }
    return ok;
}

int plugins_is_enabled_by_name(const char *filename)
{
    if (!filename || !filename[0])
        return 0;
    for (int i = 0; i < s_count; i++) {
        if (!strcasecmp(s_plugins[i].name, filename) && s_plugins[i].on)
            return 1;
    }
    return 0;
}

static int dir_exists_local(const char *path)
{
    SceUID d = sceIoDopen(path);
    if (d < 0)
        return 0;
    sceIoDclose(d);
    return 1;
}

int plugins_set_entry(const char *ark_dir, const char *runlevel, const char *prx_path, int on)
{
    if (!runlevel || !prx_path || !prx_path[0])
        return 0;
    plugins_load(ark_dir);
    const char *base = strrchr(prx_path, '/');
    base = base ? base + 1 : prx_path;

    int found = 0;
    char want_line[LINE_LEN];
    int wlen = snprintf(want_line, sizeof(want_line), "%s, %s, %s", runlevel, prx_path, on ? "on" : "off");
    if (wlen < 0 || wlen >= (int)sizeof(want_line))
        return 0;
    for (int i = 0; i < s_count; i++) {
        if (strcasecmp(s_plugins[i].name, base) != 0)
            continue;
        PluginFile *f = &s_files[s_plugins[i].file];
        if (!found) {
            found = 1;
            s_plugins[i].on = on ? 1 : 0;
            if (on && strcmp(f->lines[s_plugins[i].line], want_line) != 0) {
                char *copy = malloc((size_t)wlen + 1u);
                if (!copy)
                    return 0;
                memcpy(copy, want_line, (size_t)wlen + 1u);
                free(f->lines[s_plugins[i].line]);
                f->lines[s_plugins[i].line] = copy;
                f->dirty = 1;
            }
        } else {
            /* Never leave duplicate active entries for the same PRX across files. */
            s_plugins[i].on = 0;
        }
    }
    if (found) {
        int ok = plugins_save();
        plugins_load(ark_dir);
        return ok;
    }
    if (!on)
        return 1;

    /* Not present yet: append to existing PLUGINS.TXT if any was loaded. */
    if (s_file_count > 0) {
        PluginFile *f = &s_files[0];
        if (f->truncated)
            return 0;
        char line[LINE_LEN];
        int ll = snprintf(line, sizeof(line), "%s, %s, on", runlevel, prx_path);
        if (ll < 0 || ll >= (int)sizeof(line) || !file_push_line(f, line, ll))
            return 0;
        f->dirty = 1;
        int ok = plugins_save();
        plugins_load(ark_dir);
        return ok;
    }

    char path[200];
    if (ark_dir && ark_dir[0] && dir_exists_local(ark_dir)) {
        snprintf(path, sizeof(path), "%sPLUGINS.TXT", ark_dir);
    } else {
        char se_dir[32];
        snprintf(se_dir, sizeof(se_dir), "%s/SEPLUGINS", PSP5_ROOT);
        sceIoMkdir(se_dir, 0777);
        snprintf(path, sizeof(path), "%s/PLUGINS.TXT", se_dir);
    }

    /* Never overwrite an existing PLUGINS.TXT that failed to load earlier. */
    SceIoStat st;
    if (sceIoGetstat(path, &st) >= 0)
        return 0;

    char line[LINE_LEN];
    int len = snprintf(line, sizeof(line), "%s, %s, on\n", runlevel, prx_path);
    if (len < 0 || len >= (int)sizeof(line))
        return 0;
    int ok = atomic_write_file(path, line, len);
    plugins_load(ark_dir);
    return ok;
}
