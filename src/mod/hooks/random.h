#ifndef MOD_HOOKS_RANDOM_H
#define MOD_HOOKS_RANDOM_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <melee/sc/forward.h>
#include <sysdolphin/baselib/forward.h>

	const char* random_name(void);
	void random_create(HSD_JObj* menu, const StaticModelDesc* model, const CSSIcon* icons, bool solo, s32 canvas, u8 match);
	bool random_inside(f32 x, f32 y);
	void random_set(s32 door, bool random);
	bool random_door(s32 door);
	void random_place(f32* x, f32* y);
	void random_clamp(f32* x, f32* y);

#ifdef __cplusplus
}
#endif

#endif
