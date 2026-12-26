#include "label.h"

extern "C"
{
#include <melee/gm/forward.h>

#include <melee/lb/lb_00B0.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace label
{
	namespace
	{
		const s32 kCanvas = 1;
		// a full Random Stage Select page takes 18KB
		const s32 kHeap = 0x6000;
	}

	// the text library panics on a full heap
	bool open(u8 scene)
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

	HSD_Text* blank(s32 font, s32 canvas, f32 width, f32 height)
	{
		HSD_Text* text = HSD_SisLib_803A6754(font, canvas);

		text->font_size.x = width;
		text->font_size.y = height;
		text->default_kerning = true;
		return text;
	}

	HSD_Text* create(const char* str, f32 width, f32 height)
	{
		HSD_Text* text = blank(kMenu, kCanvas, width, height);

		HSD_SisLib_803A6B98(text, 0.0f, 0.0f, "%s", str);
		return text;
	}

	// matches the vanilla description box
	HSD_Text* desc(f32 y, const char* first, const char* second)
	{
		const f32 x = -9.5f;
		const f32 z = 17.0f;
		const f32 wide = 364.68332f;
		const f32 tall = 76.77544f;
		const f32 width = 0.031f;
		const f32 height = 0.042f;
		const f32 pitch = 34.0f;
		const f32 top = second != NULL ? -7.0f : 0.0f;
		HSD_Text* text = blank(kMenu, kCanvas, width, height);

		text->pos_x = x;
		text->pos_y = y;
		text->pos_z = z;
		text->box_size_x = wide;
		text->box_size_y = tall;

		HSD_SisLib_803A6B98(text, 0.0f, top, "%s", first);

		if (second != NULL)
			HSD_SisLib_803A6B98(text, 0.0f, top + pitch, "%s", second);

		return text;
	}

	void free(HSD_Text*& text)
	{
		if (text != NULL)
		{
			HSD_SisLib_803A5CC4(text);

			text = NULL;
		}
	}

	// the engine only reads the color
	void tint(HSD_Text* text, s32 line, const GXColor& color) { HSD_SisLib_803A74F0(text, line, const_cast<GXColor*>(&color)); }

	void place(HSD_Text* text, const Vec3& pos)
	{
		// glyphs hang below the text origin
		text->pos_x = pos.x;
		text->pos_y = -pos.y - text->font_size.y * kGlyph / 2;
		text->pos_z = pos.z;
	}

	void follow(HSD_Text* text, HSD_JObj* jobj)
	{
		Vec3 pos;

		lb_8000B1CC(jobj, NULL, &pos);

		place(text, pos);
	}
}
