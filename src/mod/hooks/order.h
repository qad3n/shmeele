#ifndef MOD_HOOKS_ORDER_H
#define MOD_HOOKS_ORDER_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

	bool order_active(u8 mode);
	u8 order_route(u8 mode, u8 from, u8 next);

#ifdef __cplusplus
}
#endif

#endif
