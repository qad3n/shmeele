#ifndef MOD_TRAINING_HUD_H
#define MOD_TRAINING_HUD_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>
#include <mod/core/label.h>
#include <mod/training/shapes.h>

#define kHudPlayers 6
#define kHudLineChars 32
// the sis font only has these marks as full width sjis
#define kHudPlus "\x81\x7B"
#define kHudPercent "\x81\x93"

typedef struct HudLine
{
	HSD_Text* text;
	HSD_Text* shadow;
	char shown[kHudLineChars];
} HudLine;

void modHudCreate(void);
void modHudDestroy(void);

f32 modHudLineHeight(void);
f32 modHudBottom(void);
bool modHudInMatch(s32 player);
bool modHudVisible(s32 player);
f32 modHudSlotX(s32 player);
f32 modHudInputY(void);

void modHudLineCreateAligned(HudLine* line, GXColor* color, LabelAlign align);
void modHudLineCreateSized(HudLine* line, GXColor* color, f32 fontWidth, f32 fontHeight);
void modHudLineFree(HudLine* line);
void modHudLinePlace(HudLine* line, f32 x, f32 y);
void modHudLineSet(HudLine* line, const char* str);
void modHudLineShow(HudLine* line, bool shown);
void modHudLineScale(HudLine* line, f32 scale);
void modHudLineColor(HudLine* line, GXColor* color);

void modHudDrawDot(f32 x, f32 y, f32 radius, const ShapeStyle* style);
void modHudDrawRect(f32 x, f32 y, f32 width, f32 height, GXColor* color);

#endif
