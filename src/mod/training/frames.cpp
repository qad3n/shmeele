#include "frames.h"

#include "config.h"
#include "fighter.h"
#include "hud.h"

extern "C"
{
#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include <melee/ft/types.h>
}

namespace frames
{
	namespace
	{
		const s32 kNone = -1;
		const s32 kLimit = 300;
		// frames after jumpsquat that make a wavedash
		const s32 kWavedash = 3;
		// largest number a summary fits
		const s32 kCap = 999;
		const s32 kLead = 99;
		const s32 kHold = 180;

		enum Advantage
		{
			AdvantageNone,
			AdvantageHit,
			AdvantageShield,
		};

		struct State
		{
			fighter::Span range;
			const char* name;
		};

		struct Slot
		{
			const char* title(s32 motion);
			void watch(Fighter* fighter);
			void follow(Fighter* fighter);
			void reset();

			bool actable;
			bool idle;
			bool stunned;
			s32 motion;
			s32 frame;
			s32 previous;
			s32 airborne;
			s32 dodge;
			bool moving;
			s32 elapsed;
			s32 first;
			s32 last;
			struct
			{
				s32 first;
				s32 last;
				s32 faf;
			} summary;
			bool summarized;
			Advantage kind;
			s32 advantage;
			s32 age;
		};

		struct Exchange
		{
			s32 defender;
			s32 attacker;
			s32 frame;
			s32 recovered;
			s32 finished;
			Advantage kind;
		};

		// the first match wins
		const State kStates[] =
		{
			{ { ftCo_MS_KneeBend, ftCo_MS_KneeBend }, "JUMPSQUAT" },
			{ { ftCo_MS_EscapeAir, ftCo_MS_EscapeAir }, "AIRDODGE" },
			{ { ftCo_MS_Landing, ftCo_MS_Landing }, "LANDING" },
			{ { ftCo_MS_LandingAirN, ftCo_MS_LandingAirLw }, "LANDING LAG" },
			{ { ftCo_MS_FallSpecial, ftCo_MS_FallSpecialB }, "HELPLESS" },
			{ { ftCo_MS_Attack11, ftCo_MS_Attack100End }, "JAB" },
			{ { ftCo_MS_AttackDash, ftCo_MS_AttackDash }, "DASH ATTACK" },
			{ { ftCo_MS_AttackS3Hi, ftCo_MS_AttackS3Lw }, "FTILT" },
			{ { ftCo_MS_AttackHi3, ftCo_MS_AttackHi3 }, "UTILT" },
			{ { ftCo_MS_AttackLw3, ftCo_MS_AttackLw3 }, "DTILT" },
			{ { ftCo_MS_AttackS4Hi, ftCo_MS_AttackS4Lw }, "FSMASH" },
			{ { ftCo_MS_AttackHi4, ftCo_MS_AttackHi4 }, "USMASH" },
			{ { ftCo_MS_AttackLw4, ftCo_MS_AttackLw4 }, "DSMASH" },
			{ { ftCo_MS_AttackAirN, ftCo_MS_AttackAirN }, "NAIR" },
			{ { ftCo_MS_AttackAirF, ftCo_MS_AttackAirF }, "FAIR" },
			{ { ftCo_MS_AttackAirB, ftCo_MS_AttackAirB }, "BAIR" },
			{ { ftCo_MS_AttackAirHi, ftCo_MS_AttackAirHi }, "UAIR" },
			{ { ftCo_MS_AttackAirLw, ftCo_MS_AttackAirLw }, "DAIR" },
			{ { ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll }, "HITSTUN" },
			{ { ftCo_MS_GuardOn, ftCo_MS_GuardOff }, "SHIELD" },
			{ { ftCo_MS_GuardSetOff, ftCo_MS_GuardSetOff }, "SHIELDSTUN" },
			{ { ftCo_MS_GuardReflect, ftCo_MS_GuardReflect }, "POWERSHIELD" },
			{ { ftCo_MS_DownBoundU, ftCo_MS_DownSpotD }, "KNOCKDOWN" },
			{ { ftCo_MS_Passive, ftCo_MS_PassiveCeil }, "TECH" },
			{ { ftCo_MS_ShieldBreakFly, ftCo_MS_Furafura }, "SHIELD BREAK" },
			{ { ftCo_MS_Catch, ftCo_MS_CatchCut }, "GRAB" },
			{ { ftCo_MS_ThrowF, ftCo_MS_ThrowLw }, "THROW" },
			{ { ftCo_MS_CapturePulledHi, ftCo_MS_CaptureFoot }, "GRABBED" },
			{ { ftCo_MS_EscapeF, ftCo_MS_EscapeB }, "ROLL" },
			{ { ftCo_MS_EscapeN, ftCo_MS_EscapeN }, "SPOTDODGE" },
			{ { ftCo_MS_ThrownF, ftCo_MS_ThrownlwWomen }, "THROWN" },
			{ { ftCo_MS_CliffCatch, ftCo_MS_CliffCatch }, "LEDGE GRAB" },
			{ { ftCo_MS_CliffWait, ftCo_MS_CliffWait }, "LEDGE" },
			{ { ftCo_MS_CliffClimbSlow, ftCo_MS_CliffClimbSlow }, "CLIMB SLOW" },
			{ { ftCo_MS_CliffClimbQuick, ftCo_MS_CliffClimbQuick }, "CLIMB" },
			{ { ftCo_MS_CliffAttackSlow, ftCo_MS_CliffAttackSlow }, "LEDGE ATK SLOW" },
			{ { ftCo_MS_CliffAttackQuick, ftCo_MS_CliffAttackQuick }, "LEDGE ATTACK" },
			{ { ftCo_MS_CliffEscapeSlow, ftCo_MS_CliffEscapeSlow }, "LEDGE ROLL SLOW" },
			{ { ftCo_MS_CliffEscapeQuick, ftCo_MS_CliffEscapeQuick }, "LEDGE ROLL" },
			{ { ftCo_MS_CliffJumpSlow1, ftCo_MS_CliffJumpSlow2 }, "LEDGE JUMP SLOW" },
			{ { ftCo_MS_CliffJumpQuick1, ftCo_MS_CliffJumpQuick2 }, "LEDGE JUMP" },
			{ { ftCo_MS_Rebirth, ftCo_MS_RebirthWait }, "RESPAWN" },
		};

		Slot g_slots[hud::kPlayers];
		Exchange g_exchange;

		bool full() { return config::value(config::Frames) == config::FramesFull; }

		const char* Slot::title(s32 motion)
		{
			if (motion == ftCo_MS_LandingFallSpecial)
			{
				if (previous != ftCo_MS_EscapeAir)
					return "LANDING";

				return dodge <= kWavedash ? "WAVEDASH" : "WAVELAND";
			}

			if (motion >= ftCo_MS_Count)
				return "SPECIAL";

			for (s32 i = 0; i < ARRAY_SIZE(kStates); i++)
			{
				if (kStates[i].range.holds(motion))
					return kStates[i].name;
			}

			return NULL;
		}

		// hitlag frames do not count
		void Slot::watch(Fighter* fighter)
		{
			if (fighter->motion_id != motion)
			{
				if (fighter->motion_id == ftCo_MS_EscapeAir)
					dodge = airborne;

				if (motion == ftCo_MS_KneeBend)
					airborne = 0;

				previous = motion;
				motion = fighter->motion_id;
				frame = 0;
			}

			if (fighter->dmg.x195c_hitlag_frames <= 0.0f)
			{
				frame++;
				airborne++;
			}
		}

		void Slot::follow(Fighter* fighter)
		{
			if (fighter::stunned(fighter))
				moving = false;
			else if (!actable && !moving && idle)
			{
				moving = true;
				elapsed = 0;
				first = kNone;
				last = kNone;
			}

			if (!moving)
				return;

			if (fighter->dmg.x195c_hitlag_frames <= 0.0f && elapsed < kCap)
				elapsed++;

			if (fighter::attacking(fighter))
			{
				if (first == kNone)
					first = elapsed;

				last = elapsed;
			}

			if (actable)
			{
				moving = false;
				summary.first = first;
				summary.last = last;
				summary.faf = elapsed;
				summarized = true;
			}
		}

		s32 find(s32 defender, Fighter* target)
		{
			s32 source = target->dmg.x18c4_source_ply;
			s32 found = fighter::kNobody;

			if (fighter::flinching(target) && source >= 0 && source < hud::kPlayers && source != defender && fighter::find(source) != NULL)
				return source;

			// a shield hit carries no source
			for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
			{
				if (i == defender || !g_slots[i].moving)
					continue;
				if (found != fighter::kNobody)
					return fighter::kNobody;

				found = i;
			}

			return found;
		}

		void begin(s32 defender, Fighter* target)
		{
			Exchange* exchange = &g_exchange;
			s32 attacker = find(defender, target);

			exchange->defender = fighter::kNobody;

			if (attacker == fighter::kNobody)
				return;

			exchange->defender = defender;
			exchange->attacker = attacker;
			exchange->frame = 0;
			exchange->recovered = kNone;
			exchange->finished = g_slots[attacker].actable ? 0 : kNone;
			exchange->kind = fighter::flinching(target) ? AdvantageHit : AdvantageShield;
		}

		// advantage is attacker frames over the target
		void settle()
		{
			Exchange* exchange = &g_exchange;

			if (exchange->defender == fighter::kNobody)
				return;

			if (fighter::find(exchange->attacker) == NULL || fighter::find(exchange->defender) == NULL || ++exchange->frame > kLimit)
			{
				exchange->defender = fighter::kNobody;
				return;
			}

			if (exchange->recovered == kNone && !g_slots[exchange->defender].stunned)
				exchange->recovered = exchange->frame;

			if (exchange->finished == kNone && g_slots[exchange->attacker].actable)
				exchange->finished = exchange->frame;

			if (exchange->recovered == kNone || exchange->finished == kNone)
				return;

			Slot* attacker = &g_slots[exchange->attacker];
			attacker->advantage = MIN(exchange->recovered - exchange->finished, kLead);
			attacker->kind = exchange->kind;
			attacker->age = 0;
			exchange->defender = fighter::kNobody;
		}

		void Slot::reset()
		{
			actable = true;
			idle = true;
			stunned = false;
			motion = kNone;
			previous = kNone;
			frame = 0;
			airborne = kWavedash + 1;
			dodge = kWavedash + 1;
			moving = false;
			summarized = false;
			kind = AdvantageNone;
			age = kHold;
		}
	}

	bool on() { return config::value(config::Frames) != config::FramesOff; }

	bool status(s32 player, char* str)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);
		s32 used;

		if (fighter == NULL)
			return false;

		const char* name = slot->title(fighter->motion_id);
		s32 left = fighter::hitstun(fighter);
		if (!slot->actable && left != fighter::kNone)
		{
			sprintf(str, "HITSTUN %d", left);
			return true;
		}

		if (!slot->actable && name != NULL)
		{
			sprintf(str, "%s %d", name, slot->frame);
			return true;
		}

		if (!slot->summarized)
			return false;

		if (slot->summary.first == kNone)
			used = sprintf(str, "FAF %d", slot->summary.faf);
		else if (slot->summary.first == slot->summary.last)
			used = sprintf(str, "HIT %d FAF %d", slot->summary.first, slot->summary.faf);
		else
			used = sprintf(str, "HIT %d-%d FAF %d", slot->summary.first, slot->summary.last, slot->summary.faf);

		if (slot->kind != AdvantageNone && slot->age < kHold)
			sprintf(str + used, " %s%d %s", slot->advantage >= 0 ? hud::kPlus : "", slot->advantage, slot->kind == AdvantageHit ? "HIT" : "SHIELD");

		return true;
	}

	// waits for the last slot
	void update(s32 player)
	{
		Slot* slot = &g_slots[player];
		Fighter* fighter = fighter::find(player);

		if (fighter != NULL && hud::playing(player))
		{
			bool stunned = fighter::stunned(fighter);

			slot->actable = fighter::actable(fighter);

			slot->watch(fighter);
			slot->follow(fighter);

			if (full() && stunned && !slot->stunned)
				begin(player, fighter);

			slot->stunned = stunned;
			slot->idle = slot->actable;

			if (slot->age < kHold)
				slot->age++;
		}

		if (player == hud::kPlayers - 1 && full())
			settle();
	}

	void create()
	{
		g_exchange.defender = fighter::kNobody;

		for (s32 i = 0; i < ARRAY_SIZE(g_slots); i++)
			g_slots[i].reset();
	}
}
