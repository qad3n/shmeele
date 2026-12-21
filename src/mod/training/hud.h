#ifndef MOD_HUD_H
#define MOD_HUD_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>

#define HUD_PLAYERS 6
/* font slot 4 is unused so canvas indices the game hardcodes never shift */
#define HUD_FONT 4
#define HUD_LINE_CHARS 32
/* sis text maps only letters digits and a few marks from ascii, these are the
 * full width sjis glyphs the font has */
#define HUD_PLUS "\x81\x7B"
#define HUD_PERCENT "\x81\x93"

/* sis text alignment values */
typedef enum HudAlign {
    HudAlign_Left,
    HudAlign_Center,
} HudAlign;

/* a readout line is the text plus its drop shadow, placed and set together */
typedef struct HudLine {
    HSD_Text* text;
    HSD_Text* shadow;
    char shown[HUD_LINE_CHARS];
} HudLine;

void modHud_Create(void);
void modHud_Destroy(void);

f32 modHud_Depth(void);
f32 modHud_LineHeight(void);
f32 modHud_Bottom(void);
bool modHud_PlayerInMatch(s32 hud_idx);
bool modHud_PlayerVisible(s32 hud_idx);
/* a player's slot along the top edge, the input row sits on its first line */
f32 modHud_SlotX(s32 hud_idx);
f32 modHud_InputY(void);

void modHud_LineCreate(HudLine* line, GXColor* color);
void modHud_LineCreateAligned(HudLine* line, GXColor* color, HudAlign align);
void modHud_LineCreateSized(HudLine* line, GXColor* color, f32 font_width,
                            f32 font_height);
void modHud_LineFree(HudLine* line);
void modHud_LinePlace(HudLine* line, f32 x, f32 y);
void modHud_LineSet(HudLine* line, const char* str);
void modHud_LineShow(HudLine* line, bool shown);
void modHud_LineScale(HudLine* line, f32 scale);
void modHud_LineColor(HudLine* line, GXColor* color);

void modHud_DrawRect(f32 x, f32 y, f32 width, f32 height, GXColor* color);

#endif
