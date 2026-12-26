#ifndef MOD_COSTUMES_DRESS_H
#define MOD_COSTUMES_DRESS_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <dolphin/mtx.h>
}

namespace dress
{
	void init(Fighter* fighter);
	u32 index(Fighter* fighter);
	void forget();
	void create(Fighter_GObj* gobj);
	void destroy(Fighter* fighter);
	void update(Fighter_GObj* gobj);
	void toggle(Fighter* fighter, s32 index, bool shown);
	void draw(Fighter_GObj* gobj, s32 pass, Mtx view);
}

#endif
