#ifndef MOD_RULES_ORDER_H
#define MOD_RULES_ORDER_H

#include <Runtime/platform.h>

bool modOrderEnabled(void);
void modOrderSetEnabled(bool enabled);
bool modOrderActive(u8 mode);
u8 modOrderRoute(u8 mode, u8 from, u8 next);

#endif
