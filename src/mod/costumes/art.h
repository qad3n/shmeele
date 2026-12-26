#ifndef MOD_COSTUMES_ART_H
#define MOD_COSTUMES_ART_H

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>
}

namespace art
{
	void open();
	void ready();
	void close();
	u8 door(s32 door, u8 joint, u8 ckind, u8 color);
	void draw(HSD_GObj* gobj, intptr_t code);
	void load();
	void reload();
	void unload();
	void stock(HSD_GObj* gobj, intptr_t code, s32 player);
	void results(HSD_GObj* gobj, intptr_t code);
}

#endif
