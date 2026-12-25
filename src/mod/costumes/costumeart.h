#ifndef MOD_COSTUMEART_H
#define MOD_COSTUMEART_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

void modCostumeArt_OpenCss(void);
void modCostumeArt_ReadyCss(void);
void modCostumeArt_CloseCss(void);
u8 modCostumeArt_Door(s32 door, u8 joint, u8 ckind, u8 color);
void modCostumeArt_DrawCss(HSD_GObj* gobj, intptr_t code);
void modCostumeArt_LoadStocks(void);
void modCostumeArt_UnloadStocks(void);
void modCostumeArt_DrawStock(HSD_GObj* gobj, intptr_t code, s32 player);
void modCostumeArt_DrawResults(HSD_GObj* gobj, intptr_t code);

#endif
