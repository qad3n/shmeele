#ifndef MOD_RULES_STAGEFIRST_H
#define MOD_RULES_STAGEFIRST_H

#include <Runtime/platform.h>

bool modStageFirstEnabled(void);
void modStageFirstSetEnabled(bool enabled);
bool modStageFirstActive(u8 mode);
u8 modStageFirstRoute(u8 mode, u8 from, u8 next);

#endif
