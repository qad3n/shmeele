#ifndef MOD_HOOKS_DRESS_H
#define MOD_HOOKS_DRESS_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <dolphin/mtx.h>

	void dress_init(Fighter* fighter);
	u32 dress_index(Fighter* fighter);
	void dress_create(Fighter_GObj* gobj);
	void dress_destroy(Fighter* fighter);
	void dress_update(Fighter_GObj* gobj);
	void dress_toggle(Fighter* fighter, s32 index, bool shown);
	void dress_draw(Fighter_GObj* gobj, s32 pass, Mtx view);

#ifdef __cplusplus
}
#endif

#endif
