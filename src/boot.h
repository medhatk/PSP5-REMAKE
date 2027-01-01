/* psp5 – made by 08Weber */
#ifndef BOOT_H
#define BOOT_H

#include "gfx.h"

/* Visar startskärmen (ca 5 s, valfri knapp hoppar över). Kräver gfx_init och sound_init.
 * Avbryts om *running blir 0. Om ready != NULL väntar uttoningen tills *ready != 0. */
void boot_run(volatile int *running, volatile int *ready);

#endif
