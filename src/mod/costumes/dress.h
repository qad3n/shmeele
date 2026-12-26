#ifndef MOD_COSTUMES_DRESS_H
#define MOD_COSTUMES_DRESS_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <dolphin/mtx.h>

void modDressInit(Fighter* fighter);
u32 modDressIndex(Fighter* fighter);
void modDressForget(void);
void modDressCreate(Fighter_GObj* gobj);
void modDressDestroy(Fighter* fighter);
void modDressUpdate(Fighter_GObj* gobj);
void modDressToggle(Fighter* fighter, s32 index, bool shown);
void modDressDraw(Fighter_GObj* gobj, s32 pass, Mtx view);

#endif
