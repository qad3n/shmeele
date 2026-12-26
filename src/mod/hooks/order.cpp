#include "order.h"

#include <mod/rules/order.h>

extern "C"
{
	bool order_active(u8 mode) { return order::active(mode); }
	u8 order_route(u8 mode, u8 from, u8 next) { return order::route(mode, from, next); }
}
