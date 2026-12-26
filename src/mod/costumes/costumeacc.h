#ifndef MOD_COSTUMES_COSTUMEACC_H
#define MOD_COSTUMES_COSTUMEACC_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <dolphin/mtx.h>

void modCostumeAccInitParts(Fighter* fighter);
u32 modCostumeAccPartsIndex(Fighter* fighter);
void modCostumeAccForget(void);
void modCostumeAccCreate(Fighter_GObj* gobj);
void modCostumeAccDestroy(Fighter* fighter);
void modCostumeAccUpdate(Fighter_GObj* gobj);
void modCostumeAccToggle(Fighter* fighter, s32 index, bool shown);
void modCostumeAccDraw(Fighter_GObj* gobj, s32 pass, Mtx view);

#endif
