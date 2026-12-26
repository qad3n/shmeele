#include "world.h"

#include <mod/training/world.h>

extern "C"
{
	void world_draw() { world::draw(); }
}
