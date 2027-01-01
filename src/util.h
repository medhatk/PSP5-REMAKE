/* psp5 – shared file/time formatting & FAT attribute helpers */
#ifndef UTIL_H
#define UTIL_H

#include <psptypes.h>
#include <pspiofilemgr.h>

void util_fmt_size(char *out, int size, u64 b);
u32 util_pack_time_dt(const ScePspDateTime *t);
void util_clear_readonly(const char *path);

#endif
