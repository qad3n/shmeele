#include "hud.h"

#include "combo.h"
#include "config.h"
#include "fighter.h"
#include "frames.h"
#include "inputs.h"
#include "landing.h"
#include "launch.h"
#include "ledge.h"
#include "tech.h"
#include <mod/core/label.h>

extern "C"
{
#include <stdio.h>
#include <string.h>

#include <melee/ft/types.h>
#include <melee/gm/gmscene.h>
#include <melee/if/ifall.h>
#include <melee/if/ifstatus.h>
#include <melee/if/types.h>
#include <melee/lb/lbcollision.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace hud
{
	namespace
	{
		// draws before the text gobjs
		const s32 kPass = 0;
		const s32 kTextClass = 9;
		const s32 kTextLink = 0x12;
		const s32 kTextPrio = 0x13;
		const s32 kClass = 0xE;
		const s32 kLink = 0xF;
		const s32 kLayer = 11;
		const s32 kPrio = 17;
		const s32 kPause = 1;
		const char kGap[] = "  ";

		struct Widget
		{
			bool slotted;
			bool (*on)(void);
			void (*create)(void);
			void (*destroy)(void);
			void (*update)(s32 player);
			bool (*status)(s32 player, char* str);
			void (*draw)(s32 player);
			void (*hide)(void);
		};

		struct Slot
		{
			void report(s32 player);
			void refresh(s32 player);

			Line tag;
			Line status;
			bool shown;
			bool actable;
		};

		// hud camera of IfAll.usd
		const f32 kEye = 64.0f;
		const f32 kView = 0.3793f;

		// hud units of about ten pixels
		const struct
		{
			f32 input;
			f32 status;
			f32 lamp;
			f32 radius;
			Vec2 shadow;
			f32 width;
			f32 height;
		} kLayout = { 22.35f, 21.3f, 1.75f, 0.28f, { 0.1f, -0.1f }, 0.019f, 0.026f };

		const f32 kVersus[kPlayers] = { -28.0f, -17.5f, 6.0f, 16.5f, -28.0f, 6.0f };
		const f32 kTraining[kPlayers] = { -8.5f, 1.5f, 11.5f, 21.5f, -8.5f, 11.5f };

		const GXColor kShadow = { 0x00, 0x00, 0x00, 0xFF };
		const GXColor kStatus = { 0xF0, 0xF0, 0xF0, 0xFF };
		const GXColor kPorts[kPlayers] =
		{
			{ 0xFF, 0x50, 0x50, 0xFF },
			{ 0x60, 0x90, 0xFF, 0xFF },
			{ 0xFF, 0xD0, 0x40, 0xFF },
			{ 0x50, 0xE0, 0x60, 0xFF },
			{ 0xC0, 0xC0, 0xC0, 0xFF },
			{ 0xC0, 0xC0, 0xC0, 0xFF },
		};

		// status items show in this order
		const Widget kWidgets[] =
		{
			{ true, inputs::on, inputs::create, inputs::destroy, inputs::update, NULL, inputs::draw, inputs::hide },
			{ true, frames::on, frames::create, NULL, frames::update, frames::status, NULL, NULL },
			{ true, tech::on, tech::create, NULL, tech::update, tech::status, NULL, NULL },
			{ true, launch::on, launch::create, NULL, launch::update, launch::status, NULL, NULL },
			{ true, ledge::on, ledge::create, NULL, ledge::update, ledge::status, NULL, NULL },
			{ false, landing::on, landing::create, NULL, landing::update, NULL, NULL, NULL },
			{ false, combo::on, combo::create, combo::destroy, combo::update, NULL, NULL, combo::hide },
		};

		const shapes::Style kFree = { { 0x40, 0xE0, 0x40, 0xFF }, { 0x40, 0xE0, 0x40, 0xFF }, 1.0f, 0.8f };
		const shapes::Style kBusy = { { 0xFF, 0x50, 0x40, 0xFF }, { 0xFF, 0x50, 0x40, 0xFF }, 1.0f, 0.8f };

		HSD_GObj* g_gobj;
		s32 g_canvas;
		Slot g_slots[kPlayers];
		const f32* g_columns;

		f32 depth() { return ifAll_GetPlayerHUDPosition(0)->z; }

		HSD_Text* print(const GXColor& color, f32 width, f32 height, label::Align align)
		{
			HSD_Text* text = label::blank(label::kSpare, g_canvas, width, height);

			// only applies to strings added after
			text->default_alignment = align;

			HSD_SisLib_803A6B98(text, 0.0f, 0.0f, " ");

			label::tint(text, 0, color);

			text->hidden = true;
			return text;
		}

		void Slot::report(s32 player)
		{
			char line[kChars];
			char first[kChars];
			char second[kChars];
			s32 items = 0;

			for (s32 i = 0; i < ARRAY_SIZE(kWidgets) && items < 2; i++)
			{
				if (kWidgets[i].status != NULL && kWidgets[i].on() && kWidgets[i].status(player, items == 0 ? first : second))
					items++;
			}

			if (items == 0)
			{
				status.show(false);
				return;
			}

			if (items == 1 || strlen(first) + strlen(kGap) + strlen(second) >= kChars)
				sprintf(line, "%s", first);
			else
				sprintf(line, "%s%s%s", first, kGap, second);

			status.place(x(player), kLayout.status);
			status.write(line);
			status.show(true);
		}

		void Slot::refresh(s32 player)
		{
			Fighter* fighter = fighter::find(player);

			// hidden players still update
			for (s32 i = 0; i < ARRAY_SIZE(kWidgets); i++)
			{
				if (kWidgets[i].on())
					kWidgets[i].update(player);
			}

			if (!tag.ready())
				return;

			shown = fighter != NULL && visible(player);
			tag.show(shown);
			if (!shown)
			{
				status.show(false);
				return;
			}

			actable = fighter::actable(fighter);

			tag.place(x(player), kLayout.input);

			report(player);
		}

		void update(HSD_GObj* gobj)
		{
			for (s32 i = 0; i < kPlayers; i++)
				g_slots[i].refresh(i);
		}

		void hide()
		{
			for (s32 i = 0; i < kPlayers; i++)
			{
				if (g_slots[i].tag.ready())
				{
					g_slots[i].tag.show(false);

					g_slots[i].status.show(false);
				}

				g_slots[i].shown = false;
			}

			for (s32 i = 0; i < ARRAY_SIZE(kWidgets); i++)
			{
				if (kWidgets[i].hide != NULL && kWidgets[i].on())
					kWidgets[i].hide();
			}
		}

		// procs are frozen while paused
		void draw(HSD_GObj* gobj, intptr_t pass)
		{
			if (pass != kPass)
				return;

			if (gm_GetDbPauseFlag(kPause))
			{
				hide();
				return;
			}

			for (s32 i = 0; i < kPlayers; i++)
			{
				if (!g_slots[i].shown)
					continue;

				dot(x(i) + kLayout.lamp, kLayout.input, kLayout.radius, g_slots[i].actable ? kFree : kBusy);

				for (s32 j = 0; j < ARRAY_SIZE(kWidgets); j++)
				{
					if (kWidgets[j].draw != NULL && kWidgets[j].on())
						kWidgets[j].draw(i);
				}
			}
		}

		bool enabled(bool slotted)
		{
			for (s32 i = 0; i < ARRAY_SIZE(kWidgets); i++)
			{
				if ((!slotted || kWidgets[i].slotted) && kWidgets[i].on())
					return true;
			}

			return false;
		}
	}

	f32 height() { return kLayout.height * label::kGlyph; }

	f32 bottom() { return -(kEye - depth()) * kView; }

	bool playing(s32 player) { return Player_GetPlayerSlotType(player) != Gm_PKind_NA; }

	bool visible(s32 player)
	{
		IfDamageState* state = &ifStatus_GetHUDInfo()->players[player];

		return state->HUD_parent_entity != NULL && !state->flags.hide_all_digits && Player_GetEntity(player) != NULL && !gm_GetDbPauseFlag(kPause);
	}

	f32 x(s32 player) { return g_columns[player]; }

	f32 y() { return kLayout.input; }

	// made before the text
	void Line::build(const GXColor& color, f32 width, f32 height, label::Align align)
	{
		m_shadow = print(kShadow, width, height, align);
		m_text = print(color, width, height, align);
		m_shown[0] = '\0';
	}

	void Line::create(const GXColor& color, f32 width, f32 height) { build(color, width, height, label::Left); }

	void Line::create(const GXColor& color, label::Align align) { build(color, kLayout.width, kLayout.height, align); }

	// the previous scene already freed the texts
	void Line::forget()
	{
		m_text = NULL;
		m_shadow = NULL;
	}

	void Line::free()
	{
		label::free(m_text);
		label::free(m_shadow);
	}

	void Line::place(f32 x, f32 y)
	{
		Vec3 pos;

		pos.x = x;
		pos.y = y;
		pos.z = depth();

		label::place(m_text, pos);

		pos.x += kLayout.shadow.x;
		pos.y += kLayout.shadow.y;

		label::place(m_shadow, pos);
	}

	void Line::write(const char* str)
	{
		if (strcmp(m_shown, str) == 0)
			return;

		strncpy(m_shown, str, kChars - 1);

		m_shown[kChars - 1] = '\0';

		HSD_SisLib_803A70A0(m_text, 0, "%s", m_shown);
		HSD_SisLib_803A70A0(m_shadow, 0, "%s", m_shown);
	}

	void Line::show(bool shown)
	{
		m_text->hidden = !shown;
		m_shadow->hidden = !shown;
	}

	// glyphs scale at draw time
	void Line::scale(f32 scale)
	{
		m_text->font_size.x = kLayout.width * scale;
		m_text->font_size.y = kLayout.height * scale;
		m_shadow->font_size = m_text->font_size;
	}

	void Line::tint(const GXColor& color) { label::tint(m_text, 0, color); }

	void dot(f32 x, f32 y, f32 radius, const shapes::Style& style)
	{
		Vec3 center;

		center.x = x;
		center.y = y;
		center.z = depth();

		shapes::begin();
		shapes::capsule(center, center, NULL, radius, style);
		shapes::end();
	}

	void rect(f32 x, f32 y, f32 width, f32 height, const GXColor& color)
	{
		Vec3 min;
		Vec3 max;

		min.x = x - width / 2;
		min.y = y - height / 2;
		min.z = depth();
		max.x = x + width / 2;
		max.y = y + height / 2;
		max.z = min.z;

		lbColl_80009DD4(&min, &max, const_cast<GXColor*>(&color));
	}

	void create()
	{
		// already freed with the previous scene
		g_gobj = NULL;

		for (s32 i = 0; i < kPlayers; i++)
		{
			g_slots[i].tag.forget();

			g_slots[i].status.forget();

			g_slots[i].shown = false;
		}

		if (!config::applies())
			return;

		config::report();

		if (!enabled(false))
			return;

		g_columns = config::training() ? kTraining : kVersus;
		g_canvas = HSD_SisLib_803A611C(label::kSpare, ifAll_GetHUDGObj(), kTextClass, kTextLink, 0, kLayer, 0, kTextPrio);
		g_gobj = GObj_Create(kClass, kLink, 0);

		GObj_SetupGXLink(g_gobj, draw, kLayer, 0);

		HSD_GObj_SetupProc(g_gobj, update, kPrio);

		bool slots = enabled(true);
		for (s32 i = 0; i < kPlayers && slots; i++)
		{
			char tag[kChars];

			if (!playing(i))
				continue;

			g_slots[i].tag.create(kPorts[i], label::Left);

			sprintf(tag, "P%d", i + 1);

			g_slots[i].tag.write(tag);

			g_slots[i].status.create(kStatus, label::Left);
		}

		for (s32 i = 0; i < ARRAY_SIZE(kWidgets); i++)
		{
			if (kWidgets[i].on())
				kWidgets[i].create();
		}
	}

	void destroy()
	{
		if (g_gobj == NULL)
			return;

		HSD_GObjFree(g_gobj);

		g_gobj = NULL;

		for (s32 i = 0; i < kPlayers; i++)
		{
			g_slots[i].tag.free();

			g_slots[i].status.free();
		}

		// off widgets hold nothing from this scene
		for (s32 i = 0; i < ARRAY_SIZE(kWidgets); i++)
		{
			if (kWidgets[i].destroy != NULL && kWidgets[i].on())
				kWidgets[i].destroy();
		}
	}
}
