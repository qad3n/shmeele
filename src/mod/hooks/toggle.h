#ifndef MOD_HOOKS_TOGGLE_H
#define MOD_HOOKS_TOGGLE_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

	void toggle_open(void);
	bool toggle_flip(void* data, u32 buttons, const u8* order);
	void toggle_close(void);
	u16 toggle_kind(u8 index);
	bool toggle_modded(void);

#ifdef __cplusplus
}
#endif

#endif
