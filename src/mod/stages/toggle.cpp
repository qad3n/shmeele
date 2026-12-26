#include "toggle.h"

#include "prefs.h"
#include "stages.h"
#include <mod/core/label.h>
#include <mod/core/log.h>
#include <mod/rules/picker.h>

extern "C"
{
#include <melee/gm/gm_1601.h>
#include <melee/lb/lb_00B0.h>
#include <melee/mn/inlines.h>
#include <melee/mn/mnmain.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/sislib.h>
}

namespace toggle
{
	namespace
	{
		const s32 kRows = 29;
		const s32 kColumn = 15;
		const s32 kLeft = 3;
		const s32 kRight = 5;
		const s32 kToggle = 2;
		const s32 kHover = 3;
		const s32 kNone = -1;
		// scale inside the vanilla name text data
		const f32 kScale = 138.0f / 256.0f;
		const s32 kPrevious = 1 << 2;
		const s32 kNext = 1 << 3;

		// mirrors MnStageSwData in mnstagesw.c
		struct Data
		{
			/* +00 */ u8 menu;
			/* +01 */ u8 hover;
			/* +02 */ u8 states[kRows];
			/* +1F */ u8 state;
			/* +20 */ HSD_JObj* joints[6];
			/* +38 */ u8 pad[8];
			/* +40 */ HSD_Text* texts[kRows];
		};

		u8 g_page;
		s32 g_first;
		s32 g_shown;
		const u8* g_order;
		HSD_Text* g_texts[kRows];

		s32 total() { return stages::pages(kRows); }

		void turn(u8 page)
		{
			g_page = page;
			g_shown = 0;

			if (page != stages::kVanilla)
				g_shown = stages::page(kRows, page - 1, &g_first);
		}

		s32 find(u8 index)
		{
			for (s32 row = 0; row < kRows; row++)
			{
				if (g_order[row] == index)
					return row;
			}

			return kNone;
		}

		s32 lookup(s32 row)
		{
			if (row >= g_shown)
				return stages::count();

			return g_first + row;
		}

		bool eligible(s32 row) { return picker::selectable(kind(g_order[row])); }

		s32 count()
		{
			s32 count = 0;

			for (s32 row = 0; row < kRows; row++)
			{
				if (eligible(row))
					count++;
			}

			return count;
		}

		HSD_JObj* joint(Data* data, s32 row)
		{
			HSD_JObj* jobj;
			s32 first;

			if (row < kColumn)
			{
				jobj = HSD_JObjGetChild(data->joints[kLeft]);
				first = 0;
			}
			else
			{
				jobj = HSD_JObjGetChild(data->joints[kRight]);
				first = kColumn;
			}

			for (s32 i = first; i < row; i++)
				jobj = HSD_JObjGetNext(jobj);

			return jobj;
		}

		void clear()
		{
			for (s32 row = 0; row < kRows; row++)
				label::free(g_texts[row]);
		}

		HSD_Text* copy(HSD_Text* vanilla, const char* name)
		{
			HSD_Text* text = label::blank(label::kMenu, mn_804D6BB5, vanilla->font_size.x, vanilla->font_size.y);

			text->pos_x = vanilla->pos_x;
			text->pos_y = vanilla->pos_y;
			text->pos_z = vanilla->pos_z;
			text->box_size_x = vanilla->box_size_x;
			text->box_size_y = vanilla->box_size_y;
			text->default_alignment = vanilla->default_alignment;
			text->default_fitting = vanilla->default_fitting;
			text->text_color = vanilla->text_color;
			text->x34.x = kScale;
			text->x34.y = kScale;

			// measured before the line scale is set
			text->x80 = text->x34;

			// right aligned lines end at their x origin
			HSD_SisLib_803A6B98(text, vanilla->box_size_x, 0.0f, "%s", name);
			return text;
		}

		void label(Data* data)
		{
			bool modded = g_page != stages::kVanilla;

			clear();

			for (s32 row = 0; row < kRows; row++)
			{
				data->texts[row]->hidden = modded;

				s32 stage = lookup(row);
				if (!modded || stage >= stages::count())
					continue;

				g_texts[row] = copy(data->texts[row], stages::name(stage));

				if (!eligible(row))
					picker::dim(g_texts[row]);
			}
		}

		// has to run before the page changes
		void save(Data* data)
		{
			for (s32 row = 0; row < kRows; row++)
			{
				if (eligible(row))
					picker::set(g_order[row], data->states[row]);
			}
		}

		void refresh(Data* data, s32 hover)
		{
			for (s32 row = 0; row < kRows; row++)
			{
				HSD_JObj* jobj = joint(data, row);
				HSD_JObj* part;

				data->states[row] = 0;

				if (!eligible(row))
				{
					HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
					continue;
				}

				data->states[row] = picker::on(g_order[row]) != 0;

				HSD_JObjClearFlagsAll(jobj, JOBJ_HIDDEN);

				lb_80011E24(jobj, &part, kToggle, -1);

				HSD_JObjReqAnimAll(part, data->states[row]);
				HSD_JObjAnimAll(part);

				if (row != hover)
				{
					lb_80011E24(jobj, &part, kHover, -1);

					HSD_JObjSetFlagsAll(part, JOBJ_HIDDEN);
				}
			}
		}

		s32 nearest(s32 row)
		{
			for (s32 step = 0; step < kRows; step++)
			{
				if (row - step >= 0 && eligible(row - step))
					return row - step;
				if (row + step < kRows && eligible(row + step))
					return row + step;
			}

			return kNone;
		}

		s32 next(s32 step)
		{
			s32 pages = total() + 1;
			u8 page = g_page;

			for (s32 i = 1; i < pages; i++)
			{
				turn((page + step * i + pages) % pages);

				if (count() != 0)
					return g_page;
			}

			turn(page);
			return page;
		}
	}

	void open()
	{
		stages::load();

		turn(stages::kVanilla);

		for (s32 row = 0; row < kRows; row++)
			g_texts[row] = NULL;
	}

	bool flip(void* data, u32 buttons, const u8* order)
	{
		Data* menu = static_cast<Data*>(data);
		u8 hover = mn_804A04F0.hovered_selection;
		u8 page = g_page;
		s32 row;
		s32 step;

		if ((buttons & kNext) != 0 && hover >= kColumn)
		{
			step = 1;
			row = hover - kColumn;
		}
		else if ((buttons & kPrevious) != 0 && hover < kColumn)
		{
			step = -1;
			row = hover + kColumn < kRows ? hover + kColumn : kRows - 1;
		}
		else
			return false;

		if (total() == 0)
			return false;

		g_order = order;

		save(menu);

		if (next(step) == page)
			return false;

		row = nearest(row);
		refresh(menu, row);

		label(menu);

		mn_804A04F0.hovered_selection = row;
		mn_804A04F0.confirmed_selection = menu->states[row];

		sfxMove();

		log::debug("stage switch page %d of %d", g_page, total());
		return true;
	}

	void close()
	{
		clear();

		turn(stages::kVanilla);
	}

	u16 kind(u8 index)
	{
		if (g_page == stages::kVanilla)
			return gm_801641CC(index);

		return stages::kind(lookup(find(index)));
	}

	bool modded() { return g_page != stages::kVanilla; }

	bool selectable(u16 kind, bool hazards)
	{
		const stages::Pack* row = stages::find(static_cast<StKind>(kind));

		return row != NULL && (!hazards || (row->flags & stages::kHazards) != 0);
	}

	bool on(u8 index, bool hazards)
	{
		s32 stage = stages::index(static_cast<StKind>(kind(index)));

		if (stage < 0)
			return false;

		return hazards ? prefs::hazards(stage) : prefs::random(stage);
	}

	void set(u8 index, bool hazards, u8 on)
	{
		s32 stage = stages::index(static_cast<StKind>(kind(index)));

		if (stage < 0)
			return;

		if (hazards)
			prefs::setHazards(stage, on);
		else
			prefs::setRandom(stage, on);
	}
}
