#ifndef MOD_TRAINING_INPUTDISPLAY_H
#define MOD_TRAINING_INPUTDISPLAY_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modInputDisplayOn(void);
void modInputDisplayCreate(void);
void modInputDisplayDestroy(void);
void modInputDisplayUpdate(s32 player);
void modInputDisplayDraw(s32 player);
void modInputDisplayHide(void);

#endif
