/* psp5 – made by 08Weber */
#ifndef PLUGINS_H
#define PLUGINS_H

#define MAX_PLUGINS 48

typedef struct {
    char name[48];     /* filnamn, t.ex. "leda.prx" */
    char where[24];    /* runlevel som i filen: "always", "game", "vsh", ... */
    unsigned char on;
    int file, line;    /* vilken fil/rad den kommer från */
} Plugin;

/* Läser ARK-mappens PLUGINS.TXT och ms0:/SEPLUGINS/PLUGINS.TXT. */
int plugins_load(const char *ark_dir);
int plugins_count(void);
Plugin *plugins_get(int i);
/* Skriver tillbaka ändrade filer – bara på/av-fältet ändras. */
int plugins_save(void);

/* Returns 1 if a plugin matching filename (e.g. "psp5_home.prx") is enabled in loaded PLUGINS.TXT. */
int plugins_is_enabled_by_name(const char *filename);
/* Enables or disables a plugin entry across PLUGINS.TXT, adding it cleanly if missing when on=1. */
int plugins_set_entry(const char *ark_dir, const char *runlevel, const char *prx_path, int on);

#endif
