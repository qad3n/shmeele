#ifndef MOD_TRAINING_LANDING_H
#define MOD_TRAINING_LANDING_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/types.h>
}

namespace landing
{
	bool on();
	void create();
	void update(s32 player);
	void draw();
}

#endif
