#ifndef MOD_STAGES_STAGEMUSIC_H
#define MOD_STAGES_STAGEMUSIC_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

void modStageMusicCreate(HSD_GObj* camera);
void modStageMusicThink(u32* trigger, s8* stickX, s8* stickY, s32 port, bool busy, u8 hover);
void modStageMusicClose(bool start, u8 hover);
s32 modStageMusicStart(s32 bgm);

#endif
