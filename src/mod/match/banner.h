#ifndef MOD_MATCH_BANNER_H
#define MOD_MATCH_BANNER_H

extern "C"
{
#include <sysdolphin/baselib/forward.h>
}

namespace banner
{
	void load();
	void unload();
	void apply(HSD_GObj* gobj);
}

#endif
