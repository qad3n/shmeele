#include "drift.h"

#include <mod/costumes/drift.h>

extern "C"
{
	bool drift_layer(HSD_TObj* tobj) { return drift::layer(tobj); }
}
