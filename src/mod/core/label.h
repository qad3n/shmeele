#ifndef MOD_CORE_LABEL_H
#define MOD_CORE_LABEL_H

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>
}

namespace label
{
	const s32 kMenu = 0;
	// font slot the game never uses
	const s32 kSpare = 4;
	const f32 kGlyph = 32.0f;

	// values of default_alignment in the text library
	enum Align
	{
		Left,
		Center,
		Right,
	};

	struct Font
	{
		f32 width;
		f32 height;
	};

	bool open(u8 scene);
	HSD_Text* blank(s32 font, s32 canvas, f32 width, f32 height);
	HSD_Text* create(const char* str, f32 width, f32 height);
	HSD_Text* desc(f32 y, const char* first, const char* second);
	void free(HSD_Text*& text);
	void tint(HSD_Text* text, s32 line, const GXColor& color);
	void place(HSD_Text* text, const Vec3& pos);
	void follow(HSD_Text* text, HSD_JObj* jobj);
}

#endif
