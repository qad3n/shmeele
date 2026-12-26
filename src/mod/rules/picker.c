#include "picker.h"

#include "hazards.h"
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/mn/types.h>
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <mod/stages/stages.h>
#include <mod/stages/switch.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

// the name the vanilla list shows for a stage it will not offer
#define kLocked 0x25
#define kTitle 83

static bool g_opened;

bool modPickerOpened(void) { return g_opened; }

void modPickerSetOpened(bool open)
{
	if (open)
		modLogDebug("hazards list open");

	g_opened = open;
}

bool modPickerSelectable(u16 kind)
{
	if (kind >= kStageFirst)
		return modSwitchSelectable(kind, g_opened);

	return gm_80164430(kind) && (!g_opened || modHazardsSupported(kind));
}

bool modPickerOn(u8 index)
{
	if (modSwitchModded())
		return modSwitchOn(index, g_opened);

	if (g_opened)
		return modHazardsOn(gm_801641CC(index));

	return gm_IsStageUnlocked(index);
}

void modPickerSet(u8 index, u8 enabled)
{
	if (modSwitchModded())
		modSwitchSet(index, g_opened, enabled);
	else if (g_opened)
		modHazardsSet(gm_801641CC(index), enabled);
	else
		gm_801641E4(index, enabled);
}

void modPickerDim(HSD_Text* text)
{
	static const GXColor kDimmed = { 0x60, 0x60, 0x60, 0xFF };

	text->text_color = kDimmed;
}

void modPickerLock(HSD_Text* text, u8 index, u8 name)
{
	if (g_opened && gm_80164430(gm_801641CC(index)))
	{
		modPickerDim(text);
		HSD_SisLib_803A6368(text, name);
		return;
	}

	HSD_SisLib_803A6368(text, kLocked);
}

void modPickerReset(MainMenuPanelData* data)
{
	data->hazards_title = NULL;
	data->hazards_title_hidden = false;
}

void modPickerUpdate(HSD_JObj* panel, MainMenuPanelData* data)
{
	static GXColor color = { 0xB4, 0xB4, 0xB4, 0xFF };

	const f32 width = 0.035f;
	const f32 height = 0.05f;

	HSD_JObj* title;

	if (mn_804A04F0.cur_menu != MENU_KIND_RULES_STAGE || !g_opened)
	{
		modLabelFree(&data->hazards_title);

		// the panel persists so the baked title comes back after the exit anim
		if (data->hazards_title_hidden && (data->state == MENU_STATE_EXIT_FROM || mn_804A04F0.cur_menu == MENU_KIND_RULES_STAGE))
		{
			lb_80011E24(panel, &title, kTitle, -1);
			HSD_JObjClearFlagsAll(title, JOBJ_HIDDEN);
			data->hazards_title_hidden = false;
		}

		return;
	}

	lb_80011E24(panel, &title, kTitle, -1);
	HSD_JObjSetFlagsAll(title, JOBJ_HIDDEN);

	data->hazards_title_hidden = true;

	if (data->hazards_title == NULL)
	{
		data->hazards_title = modLabelCreate("Stage Hazards", width, height);
		HSD_SisLib_803A74F0(data->hazards_title, 0, &color);
	}

	modLabelFollow(data->hazards_title, title);
}
