#ifndef MOD_TRAINING_LEDGE_H
#define MOD_TRAINING_LEDGE_H

#include <Runtime/platform.h>

#include <dolphin/types.h>

bool modLedgeOn(void);
void modLedgeCreate(void);
void modLedgeUpdate(s32 player);
bool modLedgeStatus(s32 player, char* str);

#endif
