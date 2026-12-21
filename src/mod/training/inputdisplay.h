#ifndef MOD_INPUTDISPLAY_H
#define MOD_INPUTDISPLAY_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modInputDisplay_IsOn(void);
void modInputDisplay_Create(void);
void modInputDisplay_Destroy(void);
void modInputDisplay_Update(s32 hud_idx);
void modInputDisplay_Draw(s32 hud_idx);
void modInputDisplay_Hide(void);

#endif
