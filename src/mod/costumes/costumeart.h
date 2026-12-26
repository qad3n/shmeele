#ifndef MOD_COSTUMES_COSTUMEART_H
#define MOD_COSTUMES_COSTUMEART_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

void modCostumeArtOpenCss(void);
void modCostumeArtReadyCss(void);
void modCostumeArtCloseCss(void);
u8 modCostumeArtDoor(s32 door, u8 joint, u8 ckind, u8 color);
void modCostumeArtDrawCss(HSD_GObj* gobj, intptr_t code);
void modCostumeArtLoadStocks(void);
void modCostumeArtLoadResults(void);
void modCostumeArtUnloadStocks(void);
void modCostumeArtDrawStock(HSD_GObj* gobj, intptr_t code, s32 player);
void modCostumeArtDrawResults(HSD_GObj* gobj, intptr_t code);

#endif
