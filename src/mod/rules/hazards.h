#ifndef MOD_RULES_HAZARDS_H
#define MOD_RULES_HAZARDS_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>

bool modHazardsEnabled(void);
void modHazardsSetEnabled(bool enabled);
bool modHazardsStageSupported(StKind kind);
bool modHazardsStageEnabled(StKind kind);
void modHazardsSetStage(StKind kind, bool enabled);
bool modHazardsActive(StKind kind);
void modHazardsReport(StKind kind);

#endif
