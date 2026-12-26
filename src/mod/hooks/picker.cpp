#include "picker.h"

#include <mod/rules/picker.h>

extern "C"
{
	bool picker_opened() { return picker::opened(); }
	void picker_open(bool open) { picker::open(open); }
	bool picker_selectable(u16 kind) { return picker::selectable(kind); }
	bool picker_on(u8 index) { return picker::on(index); }
	void picker_set(u8 index, u8 enabled) { picker::set(index, enabled); }
	void picker_lock(HSD_Text* text, u8 index, u8 name) { picker::lock(text, index, name); }
	void picker_reset(MainMenuPanelData* data) { picker::reset(data); }
	void picker_update(HSD_JObj* panel, MainMenuPanelData* data) { picker::update(panel, data); }
}
