#ifndef MOD_TRAINING_MENU_H
#define MOD_TRAINING_MENU_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/types.h>

void modMenuReset(void);
bool modMenuInput(u64 events, Menu* menu, HSD_JObj* root);
void modMenuUpdate(HSD_JObj* root);
void modMenuFree(void);

#endif
