#ifndef MOD_TRAINING_INPUTS_H
#define MOD_TRAINING_INPUTS_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modInputsOn(void);
void modInputsCreate(void);
void modInputsDestroy(void);
void modInputsUpdate(s32 player);
void modInputsDraw(s32 player);
void modInputsHide(void);

#endif
