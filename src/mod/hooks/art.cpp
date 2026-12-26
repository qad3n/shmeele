#include "art.h"

#include <mod/costumes/art.h>

extern "C"
{
	void art_open() { art::open(); }
	void art_ready() { art::ready(); }
	void art_close() { art::close(); }
	u8 art_door(s32 door, u8 joint, u8 ckind, u8 color) { return art::door(door, joint, ckind, color); }
	void art_draw(HSD_GObj* gobj, intptr_t code) { art::draw(gobj, code); }
	void art_load() { art::load(); }
	void art_reload() { art::reload(); }
	void art_unload() { art::unload(); }
	void art_stock(HSD_GObj* gobj, intptr_t code, s32 player) { art::stock(gobj, code, player); }
	void art_results(HSD_GObj* gobj, intptr_t code) { art::results(gobj, code); }
}
