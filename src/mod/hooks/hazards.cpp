#include "hazards.h"

#include <mod/rules/hazards.h>

extern "C"
{
	bool hazards_active(StKind kind) { return hazards::active(kind); }
}
