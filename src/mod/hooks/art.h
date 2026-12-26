#ifndef MOD_HOOKS_ART_H
#define MOD_HOOKS_ART_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

	void art_open(void);
	void art_ready(void);
	void art_close(void);
	u8 art_door(s32 door, u8 joint, u8 ckind, u8 color);
	void art_draw(HSD_GObj* gobj, intptr_t code);
	void art_load(void);
	void art_reload(void);
	void art_unload(void);
	void art_stock(HSD_GObj* gobj, intptr_t code, s32 player);
	void art_results(HSD_GObj* gobj, intptr_t code);

#ifdef __cplusplus
}
#endif

#endif
