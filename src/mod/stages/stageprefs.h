#ifndef MOD_STAGEPREFS_H
#define MOD_STAGEPREFS_H

#include <Runtime/platform.h>

bool modStagePrefs_InRandom(s32 index);
void modStagePrefs_SetInRandom(s32 index, bool on);
bool modStagePrefs_HasHazards(s32 index);
void modStagePrefs_SetHazards(s32 index, bool on);

#endif
