#include "ledge.h"

#include "config.h"
#include "fighter.h"
#include "hud.h"

extern "C"
{
#include <stdio.h>

#include <melee/ft/types.h>
}

namespace ledge
{
	namespace
	{
		const s32 kHold = 60;

		struct Slot
		{
			s32 remark(Fighter* fighter, char* str);

			bool taken;
			s32 frames;
		};

		Slot g_slots[hud::kPlayers];

		// scripted protection has no timer
		s32 guard(Fighter* fighter, char* str)
		{
			s32 frames = fighter::intangible(fighter);

			if (frames > 0)
				return sprintf(str, "INTANG %d", frames);

			frames = fighter::invincible(fighter);
			if (frames > 0)
				return sprintf(str, "INVINC %d", frames);
			if (fighter::scripted(fighter))
				return sprintf(str, "INTANG");

			return 0;
		}

		s32 Slot::remark(Fighter* fighter, char* str)
		{
			if (this->frames > 0)
				return sprintf(str, "LEDGE TAKEN");

			s32 frames = fighter::hang(fighter);
			if (frames != fighter::kNone)
				return sprintf(str, "DROP %d", frames);

			frames = fighter::regrab(fighter);
			if (frames > 0 && fighter->ground_or_air == GA_Air)
				return sprintf(str, "REGRAB %d", frames);

			return 0;
		}
	}

	bool on() { return config::value(config::Ledge) != config::LedgeOff; }

	// the game keeps the flag until landing
	void update(s32 player)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);

		if (fighter == NULL)
			return;

		bool taken = fighter::refused(fighter);
		if (taken && !slot->taken)
			slot->frames = kHold;
		else if (slot->frames > 0)
			slot->frames--;

		slot->taken = taken;
	}

	bool status(s32 player, char* str)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);
		char note[hud::kChars];

		if (fighter == NULL)
			return false;

		s32 used = guard(fighter, str);

		if (slot->remark(fighter, note) != 0)
		{
			sprintf(str + used, "%s%s", used != 0 ? " " : "", note);
			return true;
		}

		return used != 0;
	}

	void create()
	{
		for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
		{
			g_slots[i].taken = false;
			g_slots[i].frames = 0;
		}
	}
}
