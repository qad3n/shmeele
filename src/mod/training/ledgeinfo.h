#ifndef MOD_LEDGEINFO_H
#define MOD_LEDGEINFO_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modLedgeInfo_IsOn(void);
void modLedgeInfo_Create(void);
void modLedgeInfo_Update(s32 hud_idx);
bool modLedgeInfo_Status(s32 hud_idx, char* str);

#endif
