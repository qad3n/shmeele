#ifndef MOD_STAGES_MUSIC_H
#define MOD_STAGES_MUSIC_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

void modMusicCreate(HSD_GObj* camera);
void modMusicThink(u32* trigger, s8* stickX, s8* stickY, s32 port, bool busy, u8 hover);
void modMusicClose(bool start, u8 hover);
s32 modMusicStart(s32 bgm);

#endif
