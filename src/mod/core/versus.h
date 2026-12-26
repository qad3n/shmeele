#ifndef MOD_CORE_VERSUS_H
#define MOD_CORE_VERSUS_H

extern "C"
{
#include <Runtime/platform.h>
}

namespace versus
{
	bool applies(u8 mode);
	bool match(u8 mode);
}

#endif
