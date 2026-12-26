#include "banner.h"

#include <mod/match/banner.h>

extern "C"
{
	void banner_load() { banner::load(); }
	void banner_unload() { banner::unload(); }
	void banner_apply(HSD_GObj* gobj) { banner::apply(gobj); }
}
