#include "page.h"

#include <mod/stages/page.h>

extern "C"
{
	void page_create(void* slots) { page::create(slots); }
	void page_think(u32 trigger, bool busy, u8* hover) { page::think(trigger, busy, hover); }
	void page_name(HSD_JObj* jobj, s32 slot) { page::name(jobj, slot); }
	u32 page_preview(u32 slot) { return page::preview(slot); }
	bool page_random(u8* hover) { return page::random(hover); }
	s32 page_force(void* slots) { return page::force(slots); }
	void page_hold(void* slots) { page::hold(slots); }
	void page_drawn(StKind kind) { page::drawn(kind); }
	void page_close(SSSData* sss, s32 hover) { page::close(sss, hover); }
}
