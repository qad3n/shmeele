#include "step.h"

#include <mod/training/step.h>

extern "C"
{
	void step_poll() { step::poll(); }
}
