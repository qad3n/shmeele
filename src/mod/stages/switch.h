#ifndef MOD_STAGES_SWITCH_H
#define MOD_STAGES_SWITCH_H

#include <Runtime/platform.h>

void modSwitchOpen(void);
bool modSwitchFlip(void* data, u32 buttons, const u8* order);
void modSwitchClose(void);
u16 modSwitchKind(u8 index);
bool modSwitchModded(void);
bool modSwitchSelectable(u16 kind, bool hazards);
bool modSwitchOn(u8 index, bool hazards);
void modSwitchSet(u8 index, bool hazards, u8 on);

#endif
