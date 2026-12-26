#include "rules.h"

#include "hazards.h"
#include "letters.h"
#include "order.h"
#include "picker.h"
#include <melee/lb/lbcardgame.h>
#include <melee/lb/lbvector.h>
#include <melee/mn/mnmain.h>
#include <melee/mn/types.h>
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

#define kSlots ((s32)ARRAY_SIZE(mn_803ED1D0.x0))
// top of the vanilla description box
#define kTop 8.0f

typedef struct Row
{
	const char* label;
	LetterArt art;

	// indexed by confirmed then by line
	const char* desc[2][2];
} Row;

extern mn_803ED1D0_t mn_803ED1D0;

static const Row kRows[RULEPLUS_MOD_COUNT] = {
	{
		"Stage Hazards",
		{
			152,
			{
				{ LettersRandom, 89, 58, 1 },
				{ LettersHandicap, 1, 14, 9 },
				{ LettersRandom, 15, 11, 2 },
				{ LettersDrawn, 0, 10, 1 },
				{ LettersRandom, 15, 11, 1 },
				{ LettersFriendly, 13, 7, 2 },
				{ LettersRandom, 39, 11, 1 },
				{ LettersDestructs, 79, 10, 2 },
			},
		},
		{
			{ "Stages will not have hazards.", NULL },
			{ "Stages will have hazards.", "Set stages with the A Button." },
		},
	},
	{
		"Stage Select First",
		{
			176,
			{
				{ LettersSelection, 0, 53, 1 },
				{ LettersSelection, 56, 59, 8 },
				{ LettersFriendly, 91, 26, 8 },
				{ LettersDestructs, 79, 19, 1 },
			},
		},
		{
			{ "Pick characters, then the stage.", NULL },
			{ "Pick the stage, then characters.", "Stage Selection must be On." },
		},
	},
};

bool modRulesOwns(u8 row) { return row >= RULEPLUS_STAGE_HAZARDS; }

// mod rows reuse the on off art and value bounds of the pause row
u8 modRulesTemplate(u8 row) { return modRulesOwns(row) ? RULEPLUS_PAUSE : row; }

bool modRulesOpens(u8 row, u8 value) { return row == RULEPLUS_STAGE_SELECT || (row == RULEPLUS_STAGE_HAZARDS && value); }

u8 modRulesOrigin(void) { return modPickerOpened() ? RULEPLUS_STAGE_HAZARDS : RULEPLUS_STAGE_SELECT; }

void modRulesLoad(MenuRulesPlusData* data)
{
	s32 i;

	data->rule_values.x0.stage_hazards = modHazardsEnabled();
	data->rule_values.x0.stage_first = modOrderEnabled();

	for (i = 0; i < RULEPLUS_MOD_COUNT; i++)
		data->mod_labels[i] = NULL;
}

void modRulesSave(MenuRulesPlusData* data)
{
	bool changed = false;

	if (modHazardsEnabled() != data->rule_values.x0.stage_hazards)
	{
		modHazardsSetEnabled(data->rule_values.x0.stage_hazards);
		changed = true;
	}

	if (modOrderEnabled() != data->rule_values.x0.stage_first)
	{
		modOrderSetEnabled(data->rule_values.x0.stage_first);
		changed = true;
	}

	if (changed)
		lbCardGame_SaveChanges();
}

// NULL keeps the baked description of a vanilla row
HSD_Text* modRulesDesc(u8 row, u8 confirmed)
{
	const Row* entry;

	if (!modRulesOwns(row))
		return NULL;

	entry = &kRows[row - RULEPLUS_STAGE_HAZARDS];
	return modLabelDesc(kTop, entry->desc[confirmed][0], entry->desc[confirmed][1]);
}

void modRulesLabel(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj)
{
	s32 slot = row - RULEPLUS_STAGE_HAZARDS;

	data->mod_label_jobjs[slot] = jobj;

	if (!modLettersApply(slot, &kRows[slot].art, jobj))
	{
		modLogDebug("rule label %s drawn as text", kRows[slot].label);
		HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
	}
}

void modRulesUpdate(HSD_GObj* gobj, bool recolor)
{
	static GXColor selected = { 0x00, 0x00, 0x00, 0xFF };
	static GXColor idle = { 0x80, 0x80, 0x80, 0xFF };
	const f32 width = 0.033f;
	const f32 height = 0.043f;

	// ends the label before the value plate like the baked ones
	const f32 box = 255.0f;
	MenuRulesPlusData* data = gobj->user_data;
	s32 i;

	if (data->state == MENU_STATE_EXIT_FROM || data->state == MENU_STATE_ENTER_FROM)
	{
		for (i = 0; i < RULEPLUS_MOD_COUNT; i++)
			modLabelFree(&data->mod_labels[i]);

		return;
	}

	for (i = 0; i < RULEPLUS_MOD_COUNT; i++)
	{
		HSD_Text** label = &data->mod_labels[i];
		bool created = *label == NULL;

		// the row animation puts the art of the template row back
		if ((HSD_JObjGetFlags(data->mod_label_jobjs[i]) & JOBJ_HIDDEN) == 0)
		{
			modLettersApply(i, &kRows[i].art, data->mod_label_jobjs[i]);
			continue;
		}

		if (created)
		{
			*label = modLabelCreate(kRows[i].label, width, height);
			(*label)->box_size_x = box;
			(*label)->default_fitting = true;
		}

		modLabelFollow(*label, data->mod_label_jobjs[i]);

		if (recolor || created)
			HSD_SisLib_803A74F0(*label, 0, mn_804A04F0.hovered_selection == RULEPLUS_STAGE_HAZARDS + i ? &selected : &idle);
	}
}

HSD_JObj* modRulesSlot(MenuRulesPlusData* data, s32 visible)
{
	if (visible < kSlots)
		return data->xC[mn_803ED1D0.x0[visible]];

	return data->extra_slot;
}

// the model has only 7 row slots so an 8th row gets a bare joint
void modRulesExtend(MenuRulesPlusData* data, s32 visible)
{
	HSD_JObj* last;

	data->extra_slot = NULL;

	if (visible <= kSlots)
		return;

	last = modRulesSlot(data, kSlots - 1);
	data->extra_slot = HSD_JObjAlloc();
	data->extra_slot->flags |= ((HSD_Joint*)last->id)->flags;
	HSD_JObjAddChild(HSD_JObjGetParent(last), data->extra_slot);
}

s32 modRulesClamp(s32 visible) { return visible > kSlots ? kSlots : visible; }

void modRulesSpread(MenuRulesPlusData* data)
{
	const s32 rows = kSlots + 1;
	Vec3 first;
	Vec3 last;
	Vec3 pos;
	s32 i;

	if (data->extra_slot == NULL)
		return;

	HSD_JObjGetTranslation(modRulesSlot(data, 0), &first);
	HSD_JObjGetTranslation(modRulesSlot(data, rows - 2), &last);

	for (i = 1; i < rows; i++)
	{
		lbVector_Lerp(&first, &last, &pos, (f32)i / (rows - 1));
		HSD_JObjSetTranslate(modRulesSlot(data, i), &pos);
	}
}
