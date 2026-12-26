#include "random.h"

#include <mod/css/random.h>

extern "C"
{
	const char* random_name() { return random::name(); }
	void random_create(HSD_JObj* menu, const StaticModelDesc* model, const CSSIcon* icons, bool solo, s32 canvas, u8 match) { random::create(menu, model, icons, solo, canvas, match); }
	bool random_inside(f32 x, f32 y) { return random::inside(x, y); }
	void random_set(s32 door, bool random) { random::set(door, random); }
	bool random_door(s32 door) { return random::door(door); }
	void random_place(f32* x, f32* y) { random::place(x, y); }
	void random_clamp(f32* x, f32* y) { random::clamp(x, y); }
}
