#ifndef MOD_CORE_LABEL_H
#define MOD_CORE_LABEL_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/mtx.h>

#define kLabelMenu 0
// unused by the game so the canvas indices it hardcodes never shift
#define kLabelSpare 4
#define kLabelGlyph 32.0f

// values of default_alignment in the text library
typedef enum LabelAlign
{
	LabelAlignLeft,
	LabelAlignCenter,
	LabelAlignRight,
} LabelAlign;

bool modLabelOpen(u8 scene);
HSD_Text* modLabelBlank(s32 font, s32 canvas, f32 width, f32 height);
HSD_Text* modLabelCreate(const char* str, f32 width, f32 height);
HSD_Text* modLabelDesc(f32 y, const char* first, const char* second);
void modLabelFree(HSD_Text** text);
void modLabelPlace(HSD_Text* text, const Vec3* pos);
void modLabelFollow(HSD_Text* text, HSD_JObj* jobj);

#endif
