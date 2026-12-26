#ifndef MOD_CORE_LABEL_H
#define MOD_CORE_LABEL_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/mtx.h>

#define kLabelMenuFont 0
// unused by the game so the canvas indices it hardcodes never shift
#define kLabelSpareFont 4
#define kLabelGlyphHeight 32.0f

// values of default_alignment in the text library
typedef enum LabelAlign
{
	LabelAlignLeft,
	LabelAlignCenter,
	LabelAlignRight,
} LabelAlign;

bool modLabelOpenHeap(u8 scene);
HSD_Text* modLabelCreateBlank(s32 font, s32 canvas, f32 fontWidth, f32 fontHeight);
HSD_Text* modLabelCreate(const char* str, f32 fontWidth, f32 fontHeight);
HSD_Text* modLabelCreateDesc(f32 y, const char* first, const char* second);
void modLabelFree(HSD_Text** text);
void modLabelPlace(HSD_Text* text, const Vec3* pos);
void modLabelFollow(HSD_Text* text, HSD_JObj* jobj);

#endif
