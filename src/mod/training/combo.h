#ifndef MOD_TRAINING_COMBO_H
#define MOD_TRAINING_COMBO_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modComboOn(void);
void modComboCreate(void);
void modComboDestroy(void);
void modComboUpdate(s32 player);
void modComboHide(void);

#endif
