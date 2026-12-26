#ifndef MOD_STAGES_STAGESWITCH_H
#define MOD_STAGES_STAGESWITCH_H

#include <Runtime/platform.h>

void modStageSwitchOpen(void);
bool modStageSwitchFlip(void* data, u32 buttons, const u8* order);
void modStageSwitchClose(void);
u16 modStageSwitchKind(u8 index);
bool modStageSwitchModPage(void);
bool modStageSwitchSelectable(u16 kind, bool hazards);
bool modStageSwitchOn(u8 index, bool hazards);
void modStageSwitchSetOn(u8 index, bool hazards, u8 on);

#endif
