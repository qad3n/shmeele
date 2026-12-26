#ifndef MOD_STAGES_MUSIC_H
#define MOD_STAGES_MUSIC_H

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>
}

namespace music
{
	void create(HSD_GObj* camera);
	void think(u32* trigger, s8* stickX, s8* stickY, s32 port, bool busy, u8 hover);
	void close(bool start, u8 hover);
	s32 start(s32 bgm);
}

#endif
