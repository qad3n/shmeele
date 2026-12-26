#include "label.h"

#include <mod/core/label.h>

extern "C"
{
	bool label_open(u8 scene) { return label::open(scene); }
}
