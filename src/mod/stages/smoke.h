#ifndef MOD_SMOKE_H
#define MOD_SMOKE_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>

/* test build only, tools/smoke.py turns it on with MOD_STAGE_SMOKE */
#ifdef MOD_STAGE_SMOKE
u8 modSmoke_Mode(u8 mode);
void modSmoke_Setup(StartMeleeData* start);
void modSmoke_Watch(void);
#endif

#endif
