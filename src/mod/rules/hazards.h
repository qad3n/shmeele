#ifndef MOD_RULES_HAZARDS_H
#define MOD_RULES_HAZARDS_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/gr/forward.h>
}

namespace hazards
{
	bool enabled();
	void enable(bool enabled);
	bool supported(StKind kind);
	bool on(StKind kind);
	void set(StKind kind, bool enabled);
	bool active(StKind kind);
	void report(StKind kind);
}

#endif
