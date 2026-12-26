#ifndef MOD_TRAINING_INPUTS_H
#define MOD_TRAINING_INPUTS_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/types.h>
}

namespace inputs
{
	bool on();
	void create();
	void destroy();
	void update(s32 player);
	void draw(s32 player);
	void hide();
}

#endif
