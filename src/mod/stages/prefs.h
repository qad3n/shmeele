#ifndef MOD_STAGES_PREFS_H
#define MOD_STAGES_PREFS_H

#include <Runtime/platform.h>

bool modPrefsRandom(s32 index);
void modPrefsSetRandom(s32 index, bool on);
bool modPrefsHazards(s32 index);
void modPrefsSetHazards(s32 index, bool on);

#endif
