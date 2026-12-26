#include "tech.h"

#include "config.h"
#include "fighter.h"
#include "flight.h"
#include "hud.h"

extern "C"
{
#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include <melee/ft/types.h>
}

namespace tech
{
	namespace
	{
		const s32 kHold = 60;
		const s32 kNone = -1;
		// frames off that count as an attempt
		const s32 kEarly = 20;
		const s32 kLate = 15;
		// stick timer value after an sdi input
		const s32 kSpent = 254;

		enum Attempt
		{
			AttemptNone,
			AttemptCancel,
			AttemptTech,
		};

		struct Slot
		{
			void remark(const char* format, s32 value);
			void cancel(Fighter* fighter);
			void judge(Fighter* fighter);
			void wait(Fighter* fighter);
			void watch(Fighter* fighter);
			void count(Fighter* fighter);

			s32 motion;
			Attempt attempt;
			s32 waited;
			s32 nudges;
			f32 hitlag;
			Vec3 pos;
			s32 hold;
			char note[hud::kChars];
		};

		const fighter::Span kAerials = { ftCo_MS_AttackAirN, ftCo_MS_AttackAirLw };
		const fighter::Span kLags = { ftCo_MS_LandingAirN, ftCo_MS_LandingAirLw };
		const fighter::Span kLanding = { ftCo_MS_Landing, ftCo_MS_Landing };
		const fighter::Span kTumbles[] =
		{
			{ ftCo_MS_DamageFlyHi, ftCo_MS_DamageFlyRoll },
			{ ftCo_MS_DamageFall, ftCo_MS_DamageFall },
		};
		const fighter::Span kKnockdowns[] =
		{
			{ ftCo_MS_DownBoundU, ftCo_MS_DownBoundU },
			{ ftCo_MS_DownBoundD, ftCo_MS_DownBoundD },
		};

		Slot g_slots[hud::kPlayers];

		bool within(const fighter::Span* ranges, s32 count, s32 motion)
		{
			for (s32 i = 0; i < count; i++)
			{
				if (ranges[i].holds(motion))
					return true;
			}

			return false;
		}

		bool tumbling(s32 motion) { return within(kTumbles, ARRAY_SIZE(kTumbles), motion); }

		void Slot::remark(const char* format, s32 value)
		{
			sprintf(note, format, value);

			hold = kHold;
		}

		// the landing frame still holds the timer
		void Slot::cancel(Fighter* fighter)
		{
			s32 window = p_ftCommonData->xE4;
			s32 pressed = fighter->x67F;

			if (pressed < window)
				remark("L-CANCEL OK %d", pressed + 1);
			else if (pressed < window + kEarly)
				remark("L-CANCEL EARLY %d", pressed - window + 1);
			else
			{
				remark("NO L-CANCEL", 0);

				attempt = AttemptCancel;
				waited = 0;
			}
		}

		void Slot::judge(Fighter* fighter)
		{
			s32 window = static_cast<s32>(p_ftCommonData->x250);

			// an earlier press locked this one out
			if (fighter->x680 < window)
				remark("TECH LOCKED OUT", 0);
			else if (fighter->x680 < window + kEarly)
				remark("TECH EARLY %d", fighter->x680 - window + 1);
			else
			{
				remark("NO TECH", 0);

				attempt = AttemptTech;
				waited = 0;
			}
		}

		// a press after landing counts as late
		void Slot::wait(Fighter* fighter)
		{
			bool cancel = attempt == AttemptCancel;
			s32 pressed = cancel ? fighter->x67F : fighter->x680;

			if (attempt == AttemptNone)
				return;

			waited++;

			if (pressed == 0)
				remark(cancel ? "L-CANCEL LATE %d" : "TECH LATE %d", waited);

			if (pressed == 0 || waited >= kLate)
				attempt = AttemptNone;
		}

		void Slot::watch(Fighter* fighter)
		{
			s32 motion = fighter->motion_id;

			wait(fighter);

			if (motion == this->motion)
				return;

			if (kAerials.holds(this->motion) && kLags.holds(motion))
				cancel(fighter);
			else if (kAerials.holds(this->motion) && kLanding.holds(motion))
				remark("AUTO CANCEL", 0);
			else if (tumbling(this->motion) && within(kKnockdowns, ARRAY_SIZE(kKnockdowns), motion))
				judge(fighter);

			this->motion = motion;
		}

		// only an sdi stamps both timers
		void Slot::count(Fighter* fighter)
		{
			f32 hitlag = fighter->dmg.x195c_hitlag_frames;
			bool moved = fighter->cur_pos.x != pos.x || fighter->cur_pos.y != pos.y;
			bool spent = fighter->active_timer.lstick.x == kSpent && fighter->active_timer.lstick.y == kSpent;

			if (hitlag > this->hitlag)
				nudges = 0;
			else if (flight::pending(fighter) && moved && spent)
			{
				nudges++;

				remark("SDI %d", nudges);
			}

			this->hitlag = hitlag;
			pos = fighter->cur_pos;
		}

		bool window(Fighter* fighter, char* str)
		{
			s32 window = static_cast<s32>(p_ftCommonData->x250);
			s32 lockout = p_ftCommonData->x1C;

			if (!tumbling(fighter->motion_id) || fighter->x680 >= lockout)
				return false;

			if (fighter->x680 < window && fighter->x684 >= lockout)
				sprintf(str, "TECH OPEN %d", window - fighter->x680);
			else
				sprintf(str, "TECH LOCKED %d", lockout - fighter->x680);

			return true;
		}

		// meteor cancel opens after its own wait
		bool meteor(Fighter* fighter, char* str)
		{
			const ftCommon_MotionVars::ftCommon_MotionVars_damage* damage = &fighter->mv.co.damage;

			if (fighter::hitstun(fighter) == fighter::kNone || !damage->x1A || fighter->x8c_kb_vel.y >= 0.0f)
				return false;

			if (damage->x1B != 0)
				sprintf(str, "METEOR WAIT %d", damage->x1B);
			else
				sprintf(str, "METEOR CANCEL");

			return true;
		}
	}

	bool on() { return config::value(config::Tech) != config::TechOff; }

	void update(s32 player)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);

		if (fighter == NULL)
			return;

		if (slot->hold > 0)
			slot->hold--;

		slot->watch(fighter);
		slot->count(fighter);
	}

	bool status(s32 player, char* str)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);

		if (fighter == NULL)
			return false;
		if (meteor(fighter, str) || window(fighter, str))
			return true;
		if (slot->hold == 0)
			return false;

		sprintf(str, "%s", slot->note);
		return true;
	}

	void create()
	{
		for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
		{
			Slot* slot = &g_slots[i];

			slot->motion = kNone;
			slot->attempt = AttemptNone;
			slot->nudges = 0;
			slot->hitlag = 0.0f;
			slot->hold = 0;
		}
	}
}
