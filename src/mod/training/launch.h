#ifndef MOD_TRAINING_LAUNCH_H
#define MOD_TRAINING_LAUNCH_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modLaunchOn(void);
void modLaunchCreate(void);
void modLaunchUpdate(s32 player);
bool modLaunchStatus(s32 player, char* str);
void modLaunchDraw(void);

#endif
