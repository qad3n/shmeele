#ifndef MOD_RULES_PICKER_H
#define MOD_RULES_PICKER_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnmain.h>

bool modPickerOpened(void);
void modPickerSetOpened(bool open);
bool modPickerSelectable(u16 kind);
bool modPickerOn(u8 index);
void modPickerSet(u8 index, u8 enabled);
void modPickerDim(HSD_Text* text);
void modPickerLock(HSD_Text* text, u8 index, u8 name);
void modPickerReset(MainMenuPanelData* data);
void modPickerUpdate(HSD_JObj* panel, MainMenuPanelData* data);

#endif
