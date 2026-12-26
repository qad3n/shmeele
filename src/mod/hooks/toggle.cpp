#include "toggle.h"

#include <mod/stages/toggle.h>

extern "C"
{
	void toggle_open() { toggle::open(); }
	bool toggle_flip(void* data, u32 buttons, const u8* order) { return toggle::flip(data, buttons, order); }
	void toggle_close() { toggle::close(); }
	u16 toggle_kind(u8 index) { return toggle::kind(index); }
	bool toggle_modded() { return toggle::modded(); }
}
