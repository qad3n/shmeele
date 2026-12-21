#ifndef MOD_COMBO_H
#define MOD_COMBO_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modCombo_IsOn(void);
void modCombo_Create(void);
void modCombo_Destroy(void);
void modCombo_Update(s32 hud_idx);
void modCombo_Hide(void);

#endif
