#ifndef MOD_TRAINING_LEDGEINFO_H
#define MOD_TRAINING_LEDGEINFO_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modLedgeInfoOn(void);
void modLedgeInfoCreate(void);
void modLedgeInfoUpdate(s32 player);
bool modLedgeInfoStatus(s32 player, char* str);

#endif
