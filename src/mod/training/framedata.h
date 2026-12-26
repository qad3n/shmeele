#ifndef MOD_TRAINING_FRAMEDATA_H
#define MOD_TRAINING_FRAMEDATA_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modFrameDataOn(void);
void modFrameDataCreate(void);
void modFrameDataUpdate(s32 player);
bool modFrameDataStatus(s32 player, char* str);

#endif
