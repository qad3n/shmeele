#include "inputs.h"

#include "config.h"
#include "fighter.h"
#include "hud.h"

extern "C"
{
#include <melee/ft/kinds/ftCommon/ftCo_0A01.h>
#include <melee/ft/types.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace inputs
{
	namespace
	{
		const char kBlank[] = "       ";

		struct Button
		{
			const char* label;
			HSD_Pad bit;
			GXColor color;
		};

		struct Gate
		{
			f32 x;
			f32 gate;
		};

		struct Slot
		{
			void recolor(HSD_Pad held, HSD_Pad blocked);
			void track(Fighter* fighter, HSD_Pad held);
			HSD_Pad sample(Fighter* fighter);
			void caps(f32 x, f32 y);
			void build();

			hud::Line row;
			HSD_Pad shown;
			HSD_Pad marked;
			HSD_Pad previous;
			HSD_Pad blocked;
			bool visible;
			Vec2 lstick;
			Vec2 cstick;
		};

		const struct
		{
			Gate lstick;
			Gate cstick;
			f32 dot;
			f32 letters;
			f32 pitch;
			struct
			{
				f32 x;
				f32 width;
				f32 height;
			} cap;
			f32 width;
			f32 height;
		} kLayout = { { 2.9f, 1.0f }, { 4.1f, 0.8f }, 0.3f, 5.0f, 29.5f, { 0.25f, 0.5f, 0.85f }, 0.017f, 0.026f };

		const Button kButtons[] =
		{
			{ "A", HSD_PAD_A, { 0x00, 0xE0, 0x8C, 0xFF } },
			{ "B", HSD_PAD_B, { 0xFF, 0x40, 0x40, 0xFF } },
			{ "X", HSD_PAD_X, { 0xFF, 0xFF, 0xFF, 0xFF } },
			{ "Y", HSD_PAD_Y, { 0xFF, 0xFF, 0xFF, 0xFF } },
			{ "Z", HSD_PAD_Z, { 0x9C, 0x78, 0xFF, 0xFF } },
			{ "L", HSD_PAD_L, { 0xFF, 0xFF, 0xFF, 0xFF } },
			{ "R", HSD_PAD_R, { 0xFF, 0xFF, 0xFF, 0xFF } },
		};

		const GXColor kIdle = { 0x80, 0x80, 0x80, 0xFF };
		const GXColor kLetter = { 0xFF, 0xFF, 0xFF, 0xFF };

		// the quad tev squares the color
		const GXColor kCap = { 0xE0, 0x20, 0x20, 0xC0 };

		const shapes::Style kGate = { { 0x00, 0x00, 0x00, 0x98 }, { 0xA0, 0xA0, 0xA0, 0xFF }, 1.0f, 0.0f };
		const shapes::Style kLstick = { { 0xFF, 0xFF, 0xFF, 0xFF }, { 0xFF, 0xFF, 0xFF, 0xFF }, 1.0f, 0.0f };
		const shapes::Style kCstick = { { 0xFF, 0xB0, 0x30, 0xFF }, { 0xFF, 0xB0, 0x30, 0xFF }, 1.0f, 0.0f };

		Slot g_slots[hud::kPlayers];

		const GXColor& shade(const Button& button, HSD_Pad held, HSD_Pad blocked)
		{
			if ((blocked & button.bit) != 0)
				return kLetter;
			if ((held & button.bit) != 0)
				return button.color;

			return kIdle;
		}

		void Slot::recolor(HSD_Pad held, HSD_Pad blocked)
		{
			for (s32 i = 0; i < ARRAY_SIZE(kButtons); i++)
				label::tint(row.text(), i, shade(kButtons[i], held, blocked));

			shown = held;
			marked = blocked;
		}

		// held shoulders still shield once free
		void Slot::track(Fighter* fighter, HSD_Pad held)
		{
			HSD_Pad pressed = held & ~previous;

			if (!fighter::actable(fighter))
				blocked |= pressed & ~fighter::inputs(fighter);
			else
				blocked &= ~(HSD_PAD_L | HSD_PAD_R);

			blocked &= held;
			previous = held;
		}

		// raw pad before fighter deadzones and z folding
		HSD_Pad Slot::sample(Fighter* fighter)
		{
			HSD_Pad held;
			f32 left;
			f32 right;

			if (ftCo_IsCpuControlled(fighter))
			{
				held = ftCo_GetCpuButtons(fighter);
				lstick.x = ftCo_GetCpuLStickX(fighter);
				lstick.y = ftCo_GetCpuLStickY(fighter);
				cstick.x = ftCo_GetCpuCStickX(fighter);
				cstick.y = ftCo_GetCpuCStickY(fighter);
				left = ftCo_GetCpuLTrigger(fighter);
				right = ftCo_GetCpuRTrigger(fighter);
			}
			else
			{
				HSD_PadStatus* status = &HSD_PadGameStatus[fighter->pad_port];

				held = status->button;
				lstick.x = status->nml_stickX;
				lstick.y = status->nml_stickY;
				cstick.x = status->nml_subStickX;
				cstick.y = status->nml_subStickY;
				left = status->nml_analogL;
				right = status->nml_analogR;
			}

			if (left > p_ftCommonData->analog_shoulder_deadzone)
				held |= HSD_PAD_L;

			if (right > p_ftCommonData->analog_shoulder_deadzone)
				held |= HSD_PAD_R;

			return held;
		}

		void stick(f32 x, f32 y, f32 gate, Vec2& stick, const shapes::Style& style)
		{
			f32 travel = (gate - kLayout.dot) / 2;

			hud::dot(x, y, 0.5f * gate, kGate);
			hud::dot(x + stick.x * travel, y + stick.y * travel, 0.5f * kLayout.dot, style);
		}

		void Slot::caps(f32 x, f32 y)
		{
			f32 cell = kLayout.pitch * row.text()->font_size.x;

			for (s32 i = 0; i < ARRAY_SIZE(kButtons); i++)
			{
				if ((blocked & kButtons[i].bit) != 0)
					hud::rect(x + kLayout.letters + cell * i + kLayout.cap.x, y, kLayout.cap.width, kLayout.cap.height, kCap);
			}
		}

		void Slot::build()
		{
			row.create(kIdle, kLayout.width, kLayout.height);

			for (s32 i = 1; i < ARRAY_SIZE(kButtons); i++)
				HSD_SisLib_803A6B98(row.text(), i * kLayout.pitch, 0.0f, kButtons[i].label);

			HSD_SisLib_803A70A0(row.text(), 0, "%s", kButtons[0].label);
			HSD_SisLib_803A70A0(row.shadow(), 0, "%s", kBlank);

			recolor(0, 0);
		}
	}

	bool on() { return config::value(config::Inputs) != config::InputsOff; }

	void update(s32 player)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);

		if (!slot->row.ready())
			return;

		slot->visible = fighter != NULL && hud::visible(player);

		slot->row.show(slot->visible);

		if (fighter == NULL)
			return;

		HSD_Pad held = slot->sample(fighter);
		slot->track(fighter, held);

		if (held != slot->shown || slot->blocked != slot->marked)
			slot->recolor(held, slot->blocked);

		slot->row.place(hud::x(player) + kLayout.letters, hud::y());
	}

	void draw(s32 player)
	{
		Slot* slot = &g_slots[player];
		f32 x = hud::x(player);
		f32 y = hud::y();

		if (!slot->visible)
			return;

		stick(x + kLayout.lstick.x, y, kLayout.lstick.gate, slot->lstick, kLstick);
		stick(x + kLayout.cstick.x, y, kLayout.cstick.gate, slot->cstick, kCstick);

		slot->caps(x, y);
	}

	void hide()
	{
		for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
		{
			if (g_slots[i].row.ready())
			{
				g_slots[i].row.show(false);

				g_slots[i].visible = false;
			}
		}
	}

	void create()
	{
		for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
		{
			Slot* slot = &g_slots[i];

			slot->row.forget();

			slot->visible = false;
			slot->previous = 0;
			slot->blocked = 0;

			if (hud::playing(i))
				slot->build();
		}
	}

	void destroy()
	{
		for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
			g_slots[i].row.free();
	}
}
