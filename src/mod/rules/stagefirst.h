#ifndef MOD_STAGEFIRST_H
#define MOD_STAGEFIRST_H

#include <Runtime/platform.h>

bool modStageFirst_IsEnabled(void);
void modStageFirst_SetEnabled(bool enabled);
bool modStageFirst_IsActive(u8 mode);
u8 modStageFirst_RouteState(u8 mode, u8 prev_id, u8 next_id);

#endif
