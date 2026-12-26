#include "rules.h"

#include "hazards.h"
#include "letters.h"
#include "order.h"
#include "picker.h"
#include <mod/core/gobj.h>
#include <mod/core/label.h>
#include <mod/core/log.h>

extern "C"
{
#include <melee/lb/lbcardgame.h>
#include <melee/lb/lbvector.h>
#include <melee/mn/mnmain.h>
#include <melee/mn/types.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>

	extern mn_803ED1D0_t mn_803ED1D0;
}

namespace rules
{
	namespace
	{
		const s32 kSlots = static_cast<s32>(ARRAY_SIZE(mn_803ED1D0.x0));
		// top of the vanilla description box
		const f32 kTop = 8.0f;

		struct Row
		{
			const char* label;
			letters::Word art;

			// indexed by confirmed then by line
			const char* desc[2][2];
		};

		const Row kRows[RULEPLUS_MODS] =
		{
			{
				"Stage Hazards",
				{
					152,
					{
						{ letters::Random, 89, 58, 1 },
						{ letters::Handicap, 1, 14, 9 },
						{ letters::Random, 15, 11, 2 },
						{ letters::Drawn, 0, 10, 1 },
						{ letters::Random, 15, 11, 1 },
						{ letters::Friendly, 13, 7, 2 },
						{ letters::Random, 39, 11, 1 },
						{ letters::Destructs, 79, 10, 2 },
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
						{ letters::Selection, 0, 53, 1 },
						{ letters::Selection, 56, 59, 8 },
						{ letters::Friendly, 91, 26, 8 },
						{ letters::Destructs, 79, 19, 1 },
					},
				},
				{
					{ "Pick characters, then the stage.", NULL },
					{ "Pick the stage, then characters.", "Stage Selection must be On." },
				},
			},
		};
	}

	bool owns(u8 row) { return row >= RULEPLUS_HAZARDS; }

	u8 source(u8 row) { return owns(row) ? RULEPLUS_PAUSE : row; }

	bool opens(u8 row, u8 value) { return row == RULEPLUS_STAGE_SELECT || (row == RULEPLUS_HAZARDS && value); }

	u8 origin() { return picker::opened() ? RULEPLUS_HAZARDS : RULEPLUS_STAGE_SELECT; }

	void load(MenuRulesPlusData* data)
	{
		data->rule_values.x0.hazards = hazards::enabled();
		data->rule_values.x0.order = order::enabled();

		for (s32 i = 0; i < RULEPLUS_MODS; i++)
			data->labels[i] = NULL;
	}

	void save(MenuRulesPlusData* data)
	{
		bool changed = false;

		if (hazards::enabled() != data->rule_values.x0.hazards)
		{
			hazards::enable(data->rule_values.x0.hazards);

			changed = true;
		}

		if (order::enabled() != data->rule_values.x0.order)
		{
			order::enable(data->rule_values.x0.order);

			changed = true;
		}

		if (changed)
			lbCardGame_SaveChanges();
	}

	// NULL keeps the baked vanilla description
	HSD_Text* desc(u8 row, u8 confirmed)
	{
		if (!owns(row))
			return NULL;

		const Row* entry = &kRows[row - RULEPLUS_HAZARDS];
		return label::desc(kTop, entry->desc[confirmed][0], entry->desc[confirmed][1]);
	}

	void label(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj)
	{
		s32 slot = row - RULEPLUS_HAZARDS;

		data->joints[slot] = jobj;

		if (!letters::apply(slot, kRows[slot].art, jobj))
		{
			log::debug("rule label %s drawn as text", kRows[slot].label);

			HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
		}
	}

	void update(HSD_GObj* gobj, bool recolor)
	{
		static const GXColor kSelected = { 0x00, 0x00, 0x00, 0xFF };
		static const GXColor kIdle = { 0x80, 0x80, 0x80, 0xFF };
		const f32 width = 0.033f;
		const f32 height = 0.043f;

		// ends the label before the value plate
		const f32 box = 255.0f;
		MenuRulesPlusData* data = gobj::data<MenuRulesPlusData>(gobj);

		if (data->state == MENU_STATE_EXIT_FROM || data->state == MENU_STATE_ENTER_FROM)
		{
			for (s32 i = 0; i < RULEPLUS_MODS; i++)
				label::free(data->labels[i]);

			return;
		}

		for (s32 i = 0; i < RULEPLUS_MODS; i++)
		{
			HSD_Text*& label = data->labels[i];
			bool created = label == NULL;

			// the row animation resets the art
			if ((HSD_JObjGetFlags(data->joints[i]) & JOBJ_HIDDEN) == 0)
			{
				letters::apply(i, kRows[i].art, data->joints[i]);
				continue;
			}

			if (created)
			{
				label = label::create(kRows[i].label, width, height);
				label->box_size_x = box;
				label->default_fitting = true;
			}

			label::follow(label, data->joints[i]);

			if (recolor || created)
				label::tint(label, 0, mn_804A04F0.hovered_selection == RULEPLUS_HAZARDS + i ? kSelected : kIdle);
		}
	}

	HSD_JObj* slot(MenuRulesPlusData* data, s32 visible)
	{
		if (visible < kSlots)
			return data->xC[mn_803ED1D0.x0[visible]];

		return data->spare;
	}

	// the model has only 7 row slots
	void extend(MenuRulesPlusData* data, s32 visible)
	{
		data->spare = NULL;

		if (visible <= kSlots)
			return;

		HSD_JObj* last = slot(data, kSlots - 1);

		data->spare = HSD_JObjAlloc();
		data->spare->flags |= reinterpret_cast<HSD_Joint*>(last->id)->flags;

		HSD_JObjAddChild(HSD_JObjGetParent(last), data->spare);
	}

	s32 clamp(s32 visible) { return visible > kSlots ? kSlots : visible; }

	void spread(MenuRulesPlusData* data)
	{
		const s32 rows = kSlots + 1;
		Vec3 first;
		Vec3 last;
		Vec3 pos;

		if (data->spare == NULL)
			return;

		HSD_JObjGetTranslation(slot(data, 0), &first);
		HSD_JObjGetTranslation(slot(data, rows - 2), &last);

		for (s32 i = 1; i < rows; i++)
		{
			lbVector_Lerp(&first, &last, &pos, static_cast<f32>(i) / (rows - 1));

			HSD_JObjSetTranslate(slot(data, i), &pos);
		}
	}
}
