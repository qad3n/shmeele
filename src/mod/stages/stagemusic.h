#ifndef MOD_STAGEMUSIC_H
#define MOD_STAGEMUSIC_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

void modStageMusic_Create(HSD_GObj* camera);
void modStageMusic_Think(u32* trigger, s8* stick_x, s8* stick_y, s32 port,
                         bool busy, u8 hover);
void modStageMusic_Close(bool start, u8 hover);
s32 modStageMusic_Start(s32 bgm);

#endif
