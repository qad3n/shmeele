#ifndef MOD_TRAINING_TECH_H
#define MOD_TRAINING_TECH_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modTechOn(void);
void modTechCreate(void);
void modTechUpdate(s32 player);
bool modTechStatus(s32 player, char* str);

#endif
