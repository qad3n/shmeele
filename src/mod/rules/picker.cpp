#include "picker.h"

#include "hazards.h"
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <mod/stages/stages.h>
#include <mod/stages/toggle.h>

extern "C"
{
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/types.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace picker
{
	namespace
	{
		// vanilla name of a stage it never offers
		const s32 kLocked = 0x25;
		const s32 kTitle = 83;

		bool g_opened;
	}

	bool opened() { return g_opened; }

	void open(bool open)
	{
		if (open)
			log::debug("hazards list open");

		g_opened = open;
	}

	bool selectable(u16 kind)
	{
		if (kind >= stages::kFirst)
			return toggle::selectable(kind, g_opened);

		return gm_80164430(kind) && (!g_opened || hazards::supported(static_cast<StKind>(kind)));
	}

	bool on(u8 index)
	{
		if (toggle::modded())
			return toggle::on(index, g_opened);

		if (g_opened)
			return hazards::on(static_cast<StKind>(gm_801641CC(index)));

		return gm_IsStageUnlocked(index);
	}

	void set(u8 index, u8 enabled)
	{
		if (toggle::modded())
			toggle::set(index, g_opened, enabled);
		else if (g_opened)
			hazards::set(static_cast<StKind>(gm_801641CC(index)), enabled);
		else
			gm_801641E4(index, enabled);
	}

	void dim(HSD_Text* text)
	{
		static const GXColor kDimmed = { 0x60, 0x60, 0x60, 0xFF };

		text->text_color = kDimmed;
	}

	void lock(HSD_Text* text, u8 index, u8 name)
	{
		if (g_opened && gm_80164430(gm_801641CC(index)))
		{
			dim(text);

			HSD_SisLib_803A6368(text, name);
			return;
		}

		HSD_SisLib_803A6368(text, kLocked);
	}

	void reset(MainMenuPanelData* data)
	{
		data->title = NULL;
		data->covered = false;
	}

	void update(HSD_JObj* panel, MainMenuPanelData* data)
	{
		static const GXColor kColor = { 0xB4, 0xB4, 0xB4, 0xFF };

		const f32 width = 0.035f;
		const f32 height = 0.05f;

		HSD_JObj* title;

		if (mn_804A04F0.cur_menu != MENU_KIND_RULES_STAGE || !g_opened)
		{
			label::free(data->title);

			// the baked title returns after the exit anim
			if (data->covered && (data->state == MENU_STATE_EXIT_FROM || mn_804A04F0.cur_menu == MENU_KIND_RULES_STAGE))
			{
				lb_80011E24(panel, &title, kTitle, -1);

				HSD_JObjClearFlagsAll(title, JOBJ_HIDDEN);

				data->covered = false;
			}

			return;
		}

		lb_80011E24(panel, &title, kTitle, -1);

		HSD_JObjSetFlagsAll(title, JOBJ_HIDDEN);

		data->covered = true;

		if (data->title == NULL)
		{
			data->title = label::create("Stage Hazards", width, height);

			label::tint(data->title, 0, kColor);
		}

		label::follow(data->title, title);
	}
}
