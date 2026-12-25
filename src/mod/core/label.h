#ifndef MOD_LABEL_H
#define MOD_LABEL_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/mtx.h>

bool modLabel_OpenHeap(u8 scene);
HSD_Text* modLabel_CreateBlank(s32 font, s32 canvas, f32 font_width,
                               f32 font_height);
HSD_Text* modLabel_Create(const char* str, f32 font_width, f32 font_height);
HSD_Text* modLabel_CreateDesc(f32 y, const char* first, const char* second);
void modLabel_Free(HSD_Text** text);
void modLabel_Place(HSD_Text* text, const Vec3* pos);
void modLabel_Follow(HSD_Text* text, HSD_JObj* jobj);

#endif
