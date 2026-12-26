#ifndef MOD_RULES_ORDER_H
#define MOD_RULES_ORDER_H

extern "C"
{
#include <Runtime/platform.h>
}

namespace order
{
	bool enabled();
	void enable(bool enabled);
	bool active(u8 mode);
	u8 route(u8 mode, u8 from, u8 next);
}

#endif
