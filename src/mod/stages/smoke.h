#ifndef MOD_STAGES_SMOKE_H
#define MOD_STAGES_SMOKE_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/mn/forward.h>
}

// set by tools/smoke.py
#ifdef MOD_STAGE_SMOKE

namespace smoke
{
	u8 mode(u8 mode);
	void setup(StartMeleeData* start);
	void watch();
}

#endif

#endif
