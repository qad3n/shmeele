#ifndef MOD_TRAINING_COMBO_H
#define MOD_TRAINING_COMBO_H

extern "C"
{
#include <Runtime/platform.h>

#include <dolphin/types.h>
}

namespace combo
{
	bool on();
	void create();
	void destroy();
	void update(s32 player);
	void hide();
}

#endif
