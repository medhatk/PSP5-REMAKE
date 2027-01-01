/* psp5 – shared file/time formatting & FAT attribute helpers */
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include "util.h"
#include "datetime.h"

void util_fmt_size(char *out, int size, u64 b)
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

u32 util_pack_time_dt(const ScePspDateTime *t)
{
    if (!t || t->year < 1980 || t->year > 2043 || t->month < 1 || t->month > 12 || t->day < 1 || t->day > 31)
        return 0;
    return dt_pack(t->year, t->month, t->day, t->hour, t->minute, t->second);
}

void util_clear_readonly(const char *path)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(path, &st) < 0)
        return;
    st.st_mode |= 0777;
    st.st_attr &= ~0x01u; /* FAT read-only bit */
    sceIoChstat(path, &st,
#ifdef FIO_CST_MODE
                FIO_CST_MODE
#else
                0x0001
#endif
                |
#ifdef FIO_CST_ATTR
                FIO_CST_ATTR
#else
                0x0002
#endif
    );
}
