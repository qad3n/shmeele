#ifndef MOD_HOOKS_MUSIC_H
#define MOD_HOOKS_MUSIC_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

	void music_create(HSD_GObj* camera);
	void music_think(u32* trigger, s8* stickX, s8* stickY, s32 port, bool busy, u8 hover);
	void music_close(bool start, u8 hover);
	s32 music_start(s32 bgm);

#ifdef __cplusplus
}
#endif

#endif
