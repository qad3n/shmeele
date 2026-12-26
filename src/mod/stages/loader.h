#ifndef MOD_STAGES_LOADER_H
#define MOD_STAGES_LOADER_H

#include <mod/stages/stages.h>

extern "C"
{
#include <Runtime/platform.h>

#include <melee/gr/forward.h>
}

namespace loader
{
	const s32 kSilent = -1;

	StKind base(StKind kind);
	StKind preload(StKind kind);
	StKind enter(StKind kind);
	const char* redirect(const char* file);
	char* file(char* file);
	void ready();
	void queue(s32 bgm, s32 index, s32 track);
	void arm(s32 bgm);
	const char* track(s32 bgm, const char* file);
	const stages::Pack* current();
	s32 index();
	bool spawns();
}

#endif
