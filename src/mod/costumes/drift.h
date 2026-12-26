#ifndef MOD_COSTUMES_DRIFT_H
#define MOD_COSTUMES_DRIFT_H

extern "C"
{
#include <melee/ft/forward.h>
#include <sysdolphin/baselib/forward.h>
}

namespace drift
{
	void update(Fighter* fighter);
	bool layer(HSD_TObj* tobj);
}

#endif
