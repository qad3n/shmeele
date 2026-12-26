#ifndef MOD_CSS_RANDOMCHAR_H
#define MOD_CSS_RANDOMCHAR_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <melee/sc/forward.h>
#include <sysdolphin/baselib/forward.h>

extern const char modRandomCharName[];

void modRandomCharCreate(HSD_JObj* menu, const StaticModelDesc* model, const CSSIcon* icons, bool onePlayer, s32 canvas, u8 matchType);
bool modRandomCharOnCard(f32 x, f32 y);
void modRandomCharSetDoor(s32 door, bool random);
bool modRandomCharDoor(s32 door);
void modRandomCharPlaceToken(f32* x, f32* y);
void modRandomCharClampToken(f32* x, f32* y);

#endif
