#ifndef MOD_RULES_HAZARDS_H
#define MOD_RULES_HAZARDS_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>

bool modHazardsEnabled(void);
void modHazardsSetEnabled(bool enabled);
bool modHazardsSupported(StKind kind);
bool modHazardsOn(StKind kind);
void modHazardsSet(StKind kind, bool enabled);
bool modHazardsActive(StKind kind);
void modHazardsReport(StKind kind);

#endif
