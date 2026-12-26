#include "ruleplus.h"

#include "hazardlist.h"
#include "hazards.h"
#include "rulelabel.h"
#include "stagefirst.h"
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
#define kDescY 8.0f

typedef struct Row
{
	const char* label;
	RuleArt art;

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
				{ RuleSheetRandomStage, 89, 58, 1 },
				{ RuleSheetHandicap, 1, 14, 9 },
				{ RuleSheetRandomStage, 15, 11, 2 },
				{ RuleSheetDrawnZ, 0, 10, 1 },
				{ RuleSheetRandomStage, 15, 11, 1 },
				{ RuleSheetFriendlyFire, 13, 7, 2 },
				{ RuleSheetRandomStage, 39, 11, 1 },
				{ RuleSheetSelfDestructs, 79, 10, 2 },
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
				{ RuleSheetStageSelection, 0, 53, 1 },
				{ RuleSheetStageSelection, 56, 59, 8 },
				{ RuleSheetFriendlyFire, 91, 26, 8 },
				{ RuleSheetSelfDestructs, 79, 19, 1 },
			},
		},
		{
			{ "Pick characters, then the stage.", NULL },
			{ "Pick the stage, then characters.", "Stage Selection must be On." },
		},
	},
};

bool modRulePlusOwns(u8 row) { return row >= RULEPLUS_STAGE_HAZARDS; }

// mod rows reuse the on off art and value bounds of the pause row
u8 modRulePlusTemplate(u8 row) { return modRulePlusOwns(row) ? RULEPLUS_PAUSE : row; }

bool modRulePlusOpensStages(u8 row, u8 value) { return row == RULEPLUS_STAGE_SELECT || (row == RULEPLUS_STAGE_HAZARDS && value); }

u8 modRulePlusReturnRow(void) { return modHazardListOpened() ? RULEPLUS_STAGE_HAZARDS : RULEPLUS_STAGE_SELECT; }

void modRulePlusLoad(MenuRulesPlusData* data)
{
	s32 i;

	data->rule_values.x0.stage_hazards = modHazardsEnabled();
	data->rule_values.x0.stage_first = modStageFirstEnabled();

	for (i = 0; i < RULEPLUS_MOD_COUNT; i++)
		data->mod_labels[i] = NULL;
}

void modRulePlusSave(MenuRulesPlusData* data)
{
	bool changed = false;

	if (modHazardsEnabled() != data->rule_values.x0.stage_hazards)
	{
		modHazardsSetEnabled(data->rule_values.x0.stage_hazards);
		changed = true;
	}

	if (modStageFirstEnabled() != data->rule_values.x0.stage_first)
	{
		modStageFirstSetEnabled(data->rule_values.x0.stage_first);
		changed = true;
	}

	if (changed)
		lbCardGame_SaveChanges();
}

// NULL keeps the baked description of a vanilla row
HSD_Text* modRulePlusCreateDesc(u8 row, u8 confirmed)
{
	const Row* entry;

	if (!modRulePlusOwns(row))
		return NULL;

	entry = &kRows[row - RULEPLUS_STAGE_HAZARDS];
	return modLabelCreateDesc(kDescY, entry->desc[confirmed][0], entry->desc[confirmed][1]);
}

void modRulePlusSetLabel(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj)
{
	s32 slot = row - RULEPLUS_STAGE_HAZARDS;

	data->mod_label_jobjs[slot] = jobj;

	if (!modRuleLabelApply(slot, &kRows[slot].art, jobj))
	{
		modLogDebug("rule label %s drawn as text", kRows[slot].label);
		HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
	}
}

void modRulePlusUpdateLabels(HSD_GObj* gobj, bool recolor)
{
	static GXColor selected = { 0x00, 0x00, 0x00, 0xFF };
	static GXColor idle = { 0x80, 0x80, 0x80, 0xFF };
	const f32 fontWidth = 0.033f;
	const f32 fontHeight = 0.043f;

	// ends the label before the value plate like the baked ones
	const f32 boxWidth = 255.0f;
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
			modRuleLabelApply(i, &kRows[i].art, data->mod_label_jobjs[i]);
			continue;
		}

		if (created)
		{
			*label = modLabelCreate(kRows[i].label, fontWidth, fontHeight);
			(*label)->box_size_x = boxWidth;
			(*label)->default_fitting = true;
		}

		modLabelFollow(*label, data->mod_label_jobjs[i]);

		if (recolor || created)
			HSD_SisLib_803A74F0(*label, 0, mn_804A04F0.hovered_selection == RULEPLUS_STAGE_HAZARDS + i ? &selected : &idle);
	}
}

HSD_JObj* modRulePlusSlot(MenuRulesPlusData* data, s32 visible)
{
	if (visible < kSlots)
		return data->xC[mn_803ED1D0.x0[visible]];

	return data->extra_slot;
}

// the model has only 7 row slots so an 8th row gets a bare joint
void modRulePlusCreateSlot(MenuRulesPlusData* data, s32 visible)
{
	HSD_JObj* last;

	data->extra_slot = NULL;

	if (visible <= kSlots)
		return;

	last = modRulePlusSlot(data, kSlots - 1);
	data->extra_slot = HSD_JObjAlloc();
	data->extra_slot->flags |= ((HSD_Joint*)last->id)->flags;
	HSD_JObjAddChild(HSD_JObjGetParent(last), data->extra_slot);
}

s32 modRulePlusClamp(s32 visible) { return visible > kSlots ? kSlots : visible; }

void modRulePlusSpreadSlots(MenuRulesPlusData* data)
{
	const s32 rows = kSlots + 1;
	Vec3 first;
	Vec3 last;
	Vec3 pos;
	s32 i;

	if (data->extra_slot == NULL)
		return;

	HSD_JObjGetTranslation(modRulePlusSlot(data, 0), &first);
	HSD_JObjGetTranslation(modRulePlusSlot(data, rows - 2), &last);

	for (i = 1; i < rows; i++)
	{
		lbVector_Lerp(&first, &last, &pos, (f32)i / (rows - 1));
		HSD_JObjSetTranslate(modRulePlusSlot(data, i), &pos);
	}
}
