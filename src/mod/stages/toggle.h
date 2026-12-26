#ifndef MOD_STAGES_TOGGLE_H
#define MOD_STAGES_TOGGLE_H

extern "C"
{
#include <Runtime/platform.h>
}

namespace toggle
{
	void open();
	bool flip(void* data, u32 buttons, const u8* order);
	void close();
	u16 kind(u8 index);
	bool modded();
	bool selectable(u16 kind, bool hazards);
	bool on(u8 index, bool hazards);
	void set(u8 index, bool hazards, u8 on);
}

#endif
