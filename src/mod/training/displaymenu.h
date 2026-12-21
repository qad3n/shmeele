#ifndef MOD_DISPLAYMENU_H
#define MOD_DISPLAYMENU_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/types.h>

void modDisplayMenu_Reset(void);
bool modDisplayMenu_HandleInput(u64 events, Menu* menu, HSD_JObj* root);
void modDisplayMenu_Update(HSD_JObj* root);
void modDisplayMenu_Free(void);

#endif
