#include "logo.h"

#include <mod/title/logo.h>

extern "C"
{
	void logo_load() { logo::load(); }
	void logo_apply(HSD_JObj* jobj) { logo::apply(jobj); }
}
