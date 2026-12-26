#ifndef MOD_TRAINING_FRAMES_H
#define MOD_TRAINING_FRAMES_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/types.h>
}

namespace frames
{
	bool on();
	void create();
	void update(s32 player);
	bool status(s32 player, char* str);
}

#endif
