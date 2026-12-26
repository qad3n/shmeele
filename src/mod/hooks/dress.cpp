#include "dress.h"

#include <mod/costumes/dress.h>

extern "C"
{
	void dress_init(Fighter* fighter) { dress::init(fighter); }
	u32 dress_index(Fighter* fighter) { return dress::index(fighter); }
	void dress_create(Fighter_GObj* gobj) { dress::create(gobj); }
	void dress_destroy(Fighter* fighter) { dress::destroy(fighter); }
	void dress_update(Fighter_GObj* gobj) { dress::update(gobj); }
	void dress_toggle(Fighter* fighter, s32 index, bool shown) { dress::toggle(fighter, index, shown); }
	void dress_draw(Fighter_GObj* gobj, s32 pass, Mtx view) { dress::draw(gobj, pass, view); }
}
