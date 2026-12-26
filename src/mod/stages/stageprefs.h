#ifndef MOD_STAGES_STAGEPREFS_H
#define MOD_STAGES_STAGEPREFS_H

#include <Runtime/platform.h>

bool modStagePrefsInRandom(s32 index);
void modStagePrefsSetRandom(s32 index, bool on);
bool modStagePrefsHazards(s32 index);
void modStagePrefsSetHazards(s32 index, bool on);

#endif
