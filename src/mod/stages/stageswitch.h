#ifndef MOD_STAGESWITCH_H
#define MOD_STAGESWITCH_H

#include <Runtime/platform.h>

void modStageSwitch_Open(void);
bool modStageSwitch_Flip(void* data, u32 buttons, const u8* order);
void modStageSwitch_Close(void);
u16 modStageSwitch_Kind(u8 idx);
bool modStageSwitch_IsModPage(void);
bool modStageSwitch_IsSelectable(u16 kind, bool hazards);
bool modStageSwitch_IsOn(u8 idx, bool hazards);
void modStageSwitch_SetOn(u8 idx, bool hazards, u8 on);

#endif
