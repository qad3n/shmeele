#ifndef MOD_RULES_HAZARDLIST_H
#define MOD_RULES_HAZARDLIST_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnmain.h>

bool modHazardListOpened(void);
void modHazardListSetOpened(bool open);
bool modHazardListSelectable(u16 kind);
bool modHazardListStageOn(u8 index);
void modHazardListSetStage(u8 index, u8 enabled);
void modHazardListDim(HSD_Text* text);
void modHazardListLockName(HSD_Text* text, u8 index, u8 name);
void modHazardListResetTitle(MainMenuPanelData* data);
void modHazardListUpdateTitle(HSD_JObj* panel, MainMenuPanelData* data);

#endif
