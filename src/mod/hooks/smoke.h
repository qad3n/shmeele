#ifndef MOD_HOOKS_SMOKE_H
#define MOD_HOOKS_SMOKE_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/mn/forward.h>

#ifdef MOD_STAGE_SMOKE
	u8 smoke_mode(u8 mode);
	void smoke_setup(StartMeleeData* start);
	void smoke_watch(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
