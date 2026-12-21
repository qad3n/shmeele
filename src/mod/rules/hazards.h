#ifndef MOD_HAZARDS_H
#define MOD_HAZARDS_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>

bool modHazards_IsEnabled(void);
void modHazards_SetEnabled(bool enabled);
bool modHazards_IsStageSupported(StKind kind);
bool modHazards_IsStageEnabled(StKind kind);
void modHazards_SetStageEnabled(StKind kind, bool enabled);
bool modHazards_IsActive(StKind kind);

#endif
