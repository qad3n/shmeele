#include "smoke.h"

#include <mod/stages/smoke.h>

#ifdef MOD_STAGE_SMOKE
extern "C"
{
	u8 smoke_mode(u8 mode) { return smoke::mode(mode); }
	void smoke_setup(StartMeleeData* start) { smoke::setup(start); }
	void smoke_watch() { smoke::watch(); }
}
#endif
