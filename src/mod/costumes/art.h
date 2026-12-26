#ifndef MOD_COSTUMES_ART_H
#define MOD_COSTUMES_ART_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

void modArtOpen(void);
void modArtReady(void);
void modArtClose(void);
u8 modArtDoor(s32 door, u8 joint, u8 ckind, u8 color);
void modArtDraw(HSD_GObj* gobj, intptr_t code);
void modArtLoad(void);
void modArtLoadResults(void);
void modArtUnload(void);
void modArtDrawStock(HSD_GObj* gobj, intptr_t code, s32 player);
void modArtDrawResults(HSD_GObj* gobj, intptr_t code);

#endif
