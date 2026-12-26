#ifndef MOD_TRAINING_MENU_H
#define MOD_TRAINING_MENU_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/types.h>
}

namespace menu
{
	void reset();
	bool input(u64 events, Menu* menu, HSD_JObj* root);
	void update(HSD_JObj* root);
	void free();
}

#endif
