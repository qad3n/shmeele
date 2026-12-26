#include "menu.h"

#include <mod/training/menu.h>

extern "C"
{
	void menu_reset() { menu::reset(); }
	bool menu_input(u64 events, Menu* menu, HSD_JObj* root) { return menu::input(events, menu, root); }
	void menu_update(HSD_JObj* root) { menu::update(root); }
	void menu_free() { menu::free(); }
}
