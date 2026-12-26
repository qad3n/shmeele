#ifndef MOD_STAGES_SMOKE_H
#define MOD_STAGES_SMOKE_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>

// tools/smoke.py turns this on in its test build
#ifdef MOD_STAGE_SMOKE
u8 modSmokeMode(u8 mode);
void modSmokeSetup(StartMeleeData* start);
void modSmokeWatch(void);
#endif

#endif
