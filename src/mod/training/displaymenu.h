#ifndef MOD_TRAINING_DISPLAYMENU_H
#define MOD_TRAINING_DISPLAYMENU_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/types.h>

void modDisplayMenuReset(void);
bool modDisplayMenuInput(u64 events, Menu* menu, HSD_JObj* root);
void modDisplayMenuUpdate(HSD_JObj* root);
void modDisplayMenuFree(void);

#endif
