/* PSP5 REMAKE – Manager for the companion psp5_home.prx in-game HOME menu plugin */
#ifndef HOMEPLUGIN_H
#define HOMEPLUGIN_H

#define HOME_PRX_FILENAME "psp5_home.prx"

/* Writes <data_dir>/home.cfg matching the current PSP5 theme, language, and preferences. */
void homeplugin_write_cfg(void);

/* Ensures <data_dir>/psp5_home.prx exists and matches the embedded build (FNV-1a hash).
 * Returns 1 on success, 0 on I/O failure. */
int homeplugin_deploy_prx(void);

/* Returns 1 if psp5_home.prx is currently enabled in PLUGINS.TXT. */
int homeplugin_is_enabled(void);

/* Enables or disables psp5_home.prx safely in PLUGINS.TXT (and deploys PRX + home.cfg when ON).
 * Returns 1 on success, 0 on failure. */
int homeplugin_set_enabled(int on);

/* Syncs theme config (and refreshes PRX binary if outdated) whenever the plugin is enabled. */
void homeplugin_sync(void);

#endif
