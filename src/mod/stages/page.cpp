#include "page.h"

#include "prefs.h"
#include "stages.h"
#include <mod/core/log.h>
#include <mod/core/versus.h>

extern "C"
{
#include <dolphin/os.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/mn/inlines.h>
#include <melee/mn/types.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/tobj.h>
}

namespace page
{
	namespace
	{
		// mirrors StageListInfo in mnstagesel.c
		struct Slot
		{
			/* +00 */ HSD_JObj* icon;
			/* +04 */ s32 cooldown;
			/* +08 */ u8 state;
			/* +09 */ u8 art;
			/* +0A */ u8 random;
			/* +0B */ u8 stkind;
			/* +0C */ f32 width;
			/* +10 */ f32 height;
			/* +14 */ f32 x;
			/* +18 */ f32 y;
		};

		enum State
		{
			StateHidden,
			StateLocked,
			StateOpen,
		};

		const s32 kSlots = 22;
		const s32 kStages = 29;
		const s32 kRandom = 29;
		const s32 kNone = 30;

		// display objects with the swapped art
		const s32 kName = 0;
		const s32 kIcon = 1;
		const u32 kButton = HSD_PAD_Z;

		// the vanilla picker lowers cooldowns before drawing
		const s32 kHold = 2;

		const char kVanilla[] = "Melee";

		// reading order with front rows first
		const u8 kOrder[kSlots] = { 0, 2, 4, 6, 8, 10, 1, 3, 5, 7, 9, 11, 12, 14, 16, 18, 20, 13, 15, 17, 19, 21 };

		Slot* g_slots;
		HSD_ImageDesc* g_icons[kSlots];
		u8 g_states[kRandom];
		u32 g_hidden;
		u8 g_page;
		s32 g_first;
		s32 g_shown;

		// force_stage_id is only s8
		s32 g_forced = stages::kNone;

		s32 g_last = stages::kNone;

		s32 lookup(s32 slot)
		{
			if (g_page == stages::kVanilla)
				return stages::kNone;

			for (s32 i = 0; i < g_shown; i++)
			{
				if (kOrder[i] == slot)
					return g_first + i;
			}

			return stages::kNone;
		}

		HSD_TObj* texture(HSD_JObj* jobj, s32 index)
		{
			HSD_DObj* dobj;

			if (jobj == NULL)
				return NULL;

			for (dobj = jobj->u.dobj; dobj != NULL && index > 0; index--)
				dobj = dobj->next;

			if (dobj == NULL || dobj->mobj == NULL)
				return NULL;

			return dobj->mobj->tobj;
		}

		void paint(HSD_TObj* tobj, HSD_ImageDesc* image)
		{
			if (tobj != NULL && image != NULL)
				tobj->imagedesc = image;
		}

		void hide(HSD_JObj* jobj, bool hidden)
		{
			if (hidden)
				HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
			else
				HSD_JObjClearFlagsAll(jobj, JOBJ_HIDDEN);
		}

		// vanilla slots keep their cursor boxes
		void apply()
		{
			g_hidden = 0;

			for (s32 i = 0; i < kRandom; i++)
			{
				Slot* slot = &g_slots[i];

				g_states[i] = slot->state;

				if ((slot->icon->flags & JOBJ_HIDDEN) != 0)
					g_hidden |= 1U << i;

				slot->state = StateHidden;

				hide(slot->icon, true);
			}

			for (s32 i = 0; i < kSlots; i++)
			{
				Slot* slot = &g_slots[kOrder[i]];
				HSD_TObj* tobj = texture(slot->icon, kIcon);

				g_icons[i] = tobj != NULL ? tobj->imagedesc : NULL;

				if (i >= g_shown)
					continue;

				paint(tobj, stages::icon(g_first + i));

				slot->state = StateOpen;

				hide(slot->icon, false);
			}
		}

		// objects are already freed on scene exit
		void restore(bool objects)
		{
			for (s32 i = 0; i < kRandom; i++)
			{
				Slot* slot = &g_slots[i];

				slot->state = g_states[i];

				if (objects)
					hide(slot->icon, (g_hidden >> i) & 1);
			}

			for (s32 i = 0; objects && i < kSlots; i++)
				paint(texture(g_slots[kOrder[i]].icon, kIcon), g_icons[i]);
		}

		void show(u8 page)
		{
			if (g_page != stages::kVanilla)
				restore(true);

			g_page = page;
			if (g_page != stages::kVanilla)
			{
				g_shown = stages::page(kSlots, g_page - 1, &g_first);

				apply();
			}
		}

		bool eligible(s32 stage, s32 last) { return prefs::random(stage) && stages::kind(stage) != last; }

		s32 total(s32 last)
		{
			s32 total = 0;

			if (count() == 0)
				return 0;

			for (s32 i = 0; i < stages::count(); i++)
			{
				if (eligible(i, last))
					total++;
			}

			return total;
		}

		s32 tally(Slot* slots, s32 last)
		{
			s32 total = 0;

			for (s32 i = 0; i < kStages; i++)
			{
				if (slots[i].stkind != last && gm_80164330(slots[i].random))
					total++;
			}

			return total;
		}

		// no draw without another mod stage on
		s32 draw(Slot* slots)
		{
			s32 last = g_last;
			s32 mods = total(last);
			s32 vanilla = tally(slots, last);

			// the only stage on may repeat
			if (mods + vanilla == 0)
			{
				last = stages::kNone;
				mods = total(last);
				vanilla = tally(slots, last);
			}

			if (mods == 0)
				return stages::kNone;

			s32 pick = HSD_Randi(vanilla + mods) - vanilla;

			log::debug("random stage draw over %d vanilla and %d mod stages", vanilla, mods);

			for (s32 i = 0; pick >= 0 && i < stages::count(); i++)
			{
				if (eligible(i, last) && pick-- == 0)
				{
					drawn(stages::kind(i));
					return i;
				}
			}

			return stages::kNone;
		}
	}

	void drawn(StKind kind)
	{
		g_last = kind;

		log::debug("random stage draws kind %d", kind);
	}

	// refills an empty vanilla bag early
	void hold(void* slots)
	{
		Slot* table = static_cast<Slot*>(slots);

		for (s32 i = 0; i < kStages; i++)
		{
			if (table[i].cooldown >= 0 && gm_80164330(table[i].random))
				return;
		}

		for (s32 i = 0; i < kStages; i++)
			table[i].cooldown = table[i].stkind == g_last ? kHold : 0;
	}

	s32 count()
	{
		u8 mode = gm_GetCurrentGameMode();

		if (!versus::match(mode))
			return 0;

		return stages::pages(kSlots);
	}

	u8 current() { return g_page; }

	const char* next()
	{
		s32 first;

		if (g_page == count())
			return kVanilla;

		stages::page(kSlots, g_page, &first);
		return stages::title(first);
	}

	void create(void* slots)
	{
		g_slots = static_cast<Slot*>(slots);
		g_page = stages::kVanilla;

		stages::load();
		stages::open(count() != 0);
	}

	// clearing the hover reloads the name tag
	void think(u32 trigger, bool busy, u8* hover)
	{
		s32 pages = count();

		if (busy || pages == 0 || (trigger & kButton) == 0)
			return;

		show((g_page + 1) % (pages + 1));

		*hover = kNone;

		sfxMove();

		log::debug("stage select page %d of %d", g_page, pages);
	}

	void name(HSD_JObj* jobj, s32 slot)
	{
		s32 stage = lookup(slot);

		if (stage == stages::kNone || jobj->child == NULL)
			return;

		paint(texture(jobj->child->child, kName), stages::banner(stage));
	}

	StKind kind(s32 slot)
	{
		if (slot >= kStages || g_slots[slot].state < StateOpen)
			return static_cast<StKind>(stages::kNone);

		s32 stage = lookup(slot);
		if (stage != stages::kNone)
			return stages::kind(stage);

		return static_cast<StKind>(g_slots[slot].stkind);
	}

	// mod stages have no preview model
	u32 preview(u32 slot) { return g_page != stages::kVanilla ? kNone : slot; }

	bool random(u8* hover)
	{
		s32 stage = draw(g_slots);

		if (stage == stages::kNone)
		{
			show(stages::kVanilla);
			return false;
		}

		show(stages::locate(kSlots, stage) + 1);

		*hover = kOrder[stage - g_first];
		return true;
	}

	s32 force(void* slots)
	{
		Slot* table = static_cast<Slot*>(slots);

		if (!versus::match(gm_GetCurrentGameMode()))
			return stages::kNone;

		stages::load();

		g_forced = draw(table);
		if (g_forced == stages::kNone)
			return stages::kNone;

		return table[0].stkind;
	}

	void close(SSSData* sss, s32 hover)
	{
		s32 stage = lookup(hover);

		if (sss->start_game && stage != stages::kNone)
		{
			sss->vs.start.rules.stkind = stages::kind(stage);

			log::info("stage select picks stage %d", stage);
		}

		if (sss->start_game && g_forced != stages::kNone)
		{
			sss->vs.start.rules.stkind = stages::kind(g_forced);

			log::info("random stage picks stage %d", g_forced);
		}

		g_forced = stages::kNone;

		if (g_page != stages::kVanilla)
		{
			restore(false);

			g_page = stages::kVanilla;
		}

		stages::close();
	}
}
