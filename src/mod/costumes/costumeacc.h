#ifndef MOD_COSTUMEACC_H
#define MOD_COSTUMEACC_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

#include <dolphin/mtx.h>

/* mirrors Dress in tools/costumepack.py */
#define MOD_ACCESSORY_MAX 2
#define MOD_ACCESSORY_DYNAMICS 4

void modCostumeAcc_InitParts(Fighter* fp);
u32 modCostumeAcc_PartsIndex(Fighter* fp);
void modCostumeAcc_Forget(void);
void modCostumeAcc_Create(Fighter_GObj* gobj);
void modCostumeAcc_Destroy(Fighter* fp);
void modCostumeAcc_Update(Fighter_GObj* gobj);
void modCostumeAcc_Toggle(Fighter* fp, s32 idx, bool show);
void modCostumeAcc_Draw(Fighter_GObj* gobj, s32 pass, Mtx vmtx);

#endif
