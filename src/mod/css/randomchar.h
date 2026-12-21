#ifndef MOD_RANDOMCHAR_H
#define MOD_RANDOMCHAR_H

#include <Runtime/platform.h>

#include <melee/mn/forward.h>
#include <melee/sc/forward.h>
#include <sysdolphin/baselib/forward.h>

extern const char modRandomChar_Name[];

void modRandomChar_Create(HSD_JObj* menu, const StaticModelDesc* model,
                          const CSSIcon* icons, bool one_player, s32 canvas,
                          u8 match_type);
bool modRandomChar_IsOnCard(f32 x, f32 y);
void modRandomChar_SetDoor(s32 door, bool random);
bool modRandomChar_IsDoor(s32 door);
void modRandomChar_PlaceToken(f32* x, f32* y);
void modRandomChar_ClampToken(f32* x, f32* y);

#endif
