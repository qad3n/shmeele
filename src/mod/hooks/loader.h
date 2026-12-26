#ifndef MOD_HOOKS_LOADER_H
#define MOD_HOOKS_LOADER_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/gr/forward.h>

	StKind loader_base(StKind kind);
	StKind loader_preload(StKind kind);
	StKind loader_enter(StKind kind);
	const char* loader_redirect(const char* file);
	char* loader_file(char* file);
	const char* loader_track(s32 bgm, const char* file);
	bool loader_spawns(void);

#ifdef __cplusplus
}
#endif

#endif
