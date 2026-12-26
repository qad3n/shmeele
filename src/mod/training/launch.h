#ifndef MOD_TRAINING_LAUNCH_H
#define MOD_TRAINING_LAUNCH_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/types.h>
}

namespace launch
{
	bool on();
	void create();
	void update(s32 player);
	bool status(s32 player, char* str);
	void draw();
}

#endif
