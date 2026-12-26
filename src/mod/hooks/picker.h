#ifndef MOD_HOOKS_PICKER_H
#define MOD_HOOKS_PICKER_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnmain.h>

	bool picker_opened(void);
	void picker_open(bool open);
	bool picker_selectable(u16 kind);
	bool picker_on(u8 index);
	void picker_set(u8 index, u8 enabled);
	void picker_lock(HSD_Text* text, u8 index, u8 name);
	void picker_reset(MainMenuPanelData* data);
	void picker_update(HSD_JObj* panel, MainMenuPanelData* data);

#ifdef __cplusplus
}
#endif

#endif
