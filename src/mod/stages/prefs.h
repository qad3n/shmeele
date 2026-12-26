#ifndef MOD_STAGES_PREFS_H
#define MOD_STAGES_PREFS_H

extern "C"
{
#include <Runtime/platform.h>
}

namespace prefs
{
	bool random(s32 index);
	void setRandom(s32 index, bool on);
	bool hazards(s32 index);
	void setHazards(s32 index, bool on);
}

#endif
