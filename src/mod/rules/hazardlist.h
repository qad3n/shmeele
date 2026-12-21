#ifndef MOD_HAZARDLIST_H
#define MOD_HAZARDLIST_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnmain.h>

bool modHazardList_IsOpen(void);
void modHazardList_SetOpen(bool open);
bool modHazardList_IsSelectable(u16 kind);
bool modHazardList_IsStageOn(u8 idx);
void modHazardList_SetStageOn(u8 idx, u8 enabled);
void modHazardList_DimText(HSD_Text* text);
void modHazardList_SetLockedName(HSD_Text* text, u8 idx, u8 name);
void modHazardList_ResetTitle(MainMenuPanelData* data);
void modHazardList_UpdateTitle(HSD_JObj* panel, MainMenuPanelData* data);

#endif
