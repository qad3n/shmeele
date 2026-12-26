#ifndef MOD_STAGES_PAGE_H
#define MOD_STAGES_PAGE_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>
}

namespace page
{
	void create(void* slots);
	s32 count();
	u8 current();
	const char* next();
	void think(u32 trigger, bool busy, u8* hover);
	void name(HSD_JObj* jobj, s32 slot);
	StKind kind(s32 slot);
	u32 preview(u32 slot);
	bool random(u8* hover);
	s32 force(void* slots);
	void hold(void* slots);
	void drawn(StKind kind);
	void close(SSSData* sss, s32 hover);
}

#endif
