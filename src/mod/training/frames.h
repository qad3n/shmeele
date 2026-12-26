#ifndef MOD_TRAINING_FRAMES_H
#define MOD_TRAINING_FRAMES_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modFramesOn(void);
void modFramesCreate(void);
void modFramesUpdate(s32 player);
bool modFramesStatus(s32 player, char* str);

#endif
