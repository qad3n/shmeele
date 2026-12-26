#ifndef MOD_CSS_RANDOM_H
#define MOD_CSS_RANDOM_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <melee/sc/forward.h>
#include <sysdolphin/baselib/forward.h>

extern const char modRandomName[];

void modRandomCreate(HSD_JObj* menu, const StaticModelDesc* model, const CSSIcon* icons, bool solo, s32 canvas, u8 match);
bool modRandomInside(f32 x, f32 y);
void modRandomSet(s32 door, bool random);
bool modRandomDoor(s32 door);
void modRandomPlace(f32* x, f32* y);
void modRandomClamp(f32* x, f32* y);

#endif
