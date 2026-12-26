#include "hud.h"

#include <mod/training/hud.h>

extern "C"
{
	void hud_create() { hud::create(); }
	void hud_destroy() { hud::destroy(); }
}
