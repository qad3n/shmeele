#ifndef MOD_RULES_PICKER_H
#define MOD_RULES_PICKER_H

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnmain.h>
}

namespace picker
{
	bool opened();
	void open(bool open);
	bool selectable(u16 kind);
	bool on(u8 index);
	void set(u8 index, u8 enabled);
	void dim(HSD_Text* text);
	void lock(HSD_Text* text, u8 index, u8 name);
	void reset(MainMenuPanelData* data);
	void update(HSD_JObj* panel, MainMenuPanelData* data);
}

#endif
