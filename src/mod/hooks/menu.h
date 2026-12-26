#ifndef MOD_HOOKS_MENU_H
#define MOD_HOOKS_MENU_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnmain.h>

	void menu_reset(void);
	bool menu_input(u64 events, Menu* menu, HSD_JObj* root);
	void menu_update(HSD_JObj* root);
	void menu_free(void);

#ifdef __cplusplus
}
#endif

#endif
