#ifndef MOD_FRAMEDATA_H
#define MOD_FRAMEDATA_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modFrameData_IsOn(void);
void modFrameData_Create(void);
void modFrameData_Update(s32 hud_idx);
bool modFrameData_Status(s32 hud_idx, char* str);

#endif
