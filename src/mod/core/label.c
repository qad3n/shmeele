#include "label.h"

#include <melee/gm/forward.h>

#include <melee/lb/lb_00B0.h>
#include <sysdolphin/baselib/sislib.h>

#define kCanvas 1
// a full mod page of Random Stage Select over the vanilla names is 18 KB
#define kHeap 0x6000

// the text library stops the game when its heap is full
bool modLabelOpenHeap(u8 scene)
{
	switch (scene)
	{
		case GS_MENU:
		case GS_CSS:
		case GS_TOU_SETUP:
			HSD_SisLib_803A6048(kHeap);
			return true;

		default:
			return false;
	}
}

HSD_Text* modLabelCreateBlank(s32 font, s32 canvas, f32 fontWidth, f32 fontHeight)
{
	HSD_Text* text = HSD_SisLib_803A6754(font, canvas);

	text->font_size.x = fontWidth;
	text->font_size.y = fontHeight;
	text->default_kerning = true;
	return text;
}

HSD_Text* modLabelCreate(const char* str, f32 fontWidth, f32 fontHeight)
{
	HSD_Text* text = modLabelCreateBlank(kLabelMenuFont, kCanvas, fontWidth, fontHeight);

	HSD_SisLib_803A6B98(text, 0.0f, 0.0f, "%s", str);
	return text;
}

// matches the box of the game's menu description texts
HSD_Text* modLabelCreateDesc(f32 y, const char* first, const char* second)
{
	const f32 x = -9.5f;
	const f32 z = 17.0f;
	const f32 width = 364.68332f;
	const f32 height = 76.77544f;
	const f32 fontWidth = 0.031f;
	const f32 fontHeight = 0.042f;
	const f32 lineHeight = 34.0f;
	HSD_Text* text = modLabelCreateBlank(kLabelMenuFont, kCanvas, fontWidth, fontHeight);

	text->pos_x = x;
	text->pos_y = y;
	text->pos_z = z;
	text->box_size_x = width;
	text->box_size_y = height;
	HSD_SisLib_803A6B98(text, 0.0f, 0.0f, "%s", first);

	if (second != NULL)
		HSD_SisLib_803A6B98(text, 0.0f, lineHeight, "%s", second);

	return text;
}

void modLabelFree(HSD_Text** text)
{
	if (*text != NULL)
	{
		HSD_SisLib_803A5CC4(*text);
		*text = NULL;
	}
}

void modLabelPlace(HSD_Text* text, const Vec3* pos)
{
	// glyphs hang below the text origin so lift by half a glyph
	text->pos_x = pos->x;
	text->pos_y = -pos->y - text->font_size.y * kLabelGlyphHeight / 2;
	text->pos_z = pos->z;
}

void modLabelFollow(HSD_Text* text, HSD_JObj* jobj)
{
	Vec3 pos;

	lb_8000B1CC(jobj, NULL, &pos);
	modLabelPlace(text, &pos);
}
