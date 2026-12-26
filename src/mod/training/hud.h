#ifndef MOD_TRAINING_HUD_H
#define MOD_TRAINING_HUD_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>
#include <mod/core/label.h>
#include <mod/training/shapes.h>

#define kHudPlayers 6
#define kHudChars 32
// the sis font only has these marks as full width sjis
#define kHudPlus "\x81\x7B"
#define kHudPercent "\x81\x93"

typedef struct HudLine
{
	HSD_Text* text;
	HSD_Text* shadow;
	char shown[kHudChars];
} HudLine;

void modHudCreate(void);
void modHudDestroy(void);

f32 modHudHeight(void);
f32 modHudBottom(void);
bool modHudPlaying(s32 player);
bool modHudVisible(s32 player);
f32 modHudX(s32 player);
f32 modHudY(void);

void modHudAdd(HudLine* line, GXColor* color, LabelAlign align);
void modHudAddSized(HudLine* line, GXColor* color, f32 width, f32 height);
void modHudFree(HudLine* line);
void modHudPlace(HudLine* line, f32 x, f32 y);
void modHudWrite(HudLine* line, const char* str);
void modHudShow(HudLine* line, bool shown);
void modHudScale(HudLine* line, f32 scale);
void modHudColor(HudLine* line, GXColor* color);

void modHudDot(f32 x, f32 y, f32 radius, const ShapeStyle* style);
void modHudRect(f32 x, f32 y, f32 width, f32 height, GXColor* color);

#endif
