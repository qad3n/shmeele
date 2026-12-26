#ifndef MOD_TRAINING_HUD_H
#define MOD_TRAINING_HUD_H

#include <mod/core/label.h>
#include <mod/training/shapes.h>

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>
}

namespace hud
{
	const s32 kPlayers = 6;
	const s32 kChars = 32;
	// full width sjis marks
	const char kPlus[] = "\x81\x7B";
	const char kPercent[] = "\x81\x93";

	// text over its own drop shadow
	class Line
	{
	public:
		void create(const GXColor& color, label::Align align);
		void create(const GXColor& color, f32 width, f32 height);
		void forget();
		void free();

		bool ready() const { return m_text != NULL; }
		HSD_Text* text() const { return m_text; }
		HSD_Text* shadow() const { return m_shadow; }

		void place(f32 x, f32 y);
		void write(const char* str);
		void show(bool shown);
		void scale(f32 scale);
		void tint(const GXColor& color);

	private:
		void build(const GXColor& color, f32 width, f32 height, label::Align align);

		HSD_Text* m_text;
		HSD_Text* m_shadow;
		char m_shown[kChars];
	};

	void create();
	void destroy();

	f32 height();
	f32 bottom();
	bool playing(s32 player);
	bool visible(s32 player);
	f32 x(s32 player);
	f32 y();

	void dot(f32 x, f32 y, f32 radius, const shapes::Style& style);
	void rect(f32 x, f32 y, f32 width, f32 height, const GXColor& color);
}

#endif
