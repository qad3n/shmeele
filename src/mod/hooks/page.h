#ifndef MOD_HOOKS_PAGE_H
#define MOD_HOOKS_PAGE_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

	void page_create(void* slots);
	void page_think(u32 trigger, bool busy, u8* hover);
	void page_name(HSD_JObj* jobj, s32 slot);
	u32 page_preview(u32 slot);
	bool page_random(u8* hover);
	s32 page_force(void* slots);
	void page_hold(void* slots);
	void page_drawn(StKind kind);
	void page_close(SSSData* sss, s32 hover);

#ifdef __cplusplus
}
#endif

#endif
