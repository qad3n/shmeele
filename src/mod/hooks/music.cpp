#include "music.h"

#include <mod/stages/music.h>

extern "C"
{
	void music_create(HSD_GObj* camera) { music::create(camera); }
	void music_think(u32* trigger, s8* stickX, s8* stickY, s32 port, bool busy, u8 hover) { music::think(trigger, stickX, stickY, port, busy, hover); }
	void music_close(bool start, u8 hover) { music::close(start, hover); }
	s32 music_start(s32 bgm) { return music::start(bgm); }
}
