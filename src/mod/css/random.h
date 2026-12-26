#ifndef MOD_CSS_RANDOM_H
#define MOD_CSS_RANDOM_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <melee/sc/forward.h>
#include <sysdolphin/baselib/forward.h>
}

namespace random
{
	const char* name();

	void create(HSD_JObj* menu, const StaticModelDesc* model, const CSSIcon* icons, bool solo, s32 canvas, u8 match);
	bool inside(f32 x, f32 y);
	void set(s32 door, bool random);
	bool door(s32 door);
	void place(f32* x, f32* y);
	void clamp(f32* x, f32* y);
}

#endif
