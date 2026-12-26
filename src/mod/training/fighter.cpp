#include "fighter.h"

#include <mod/core/gobj.h>

extern "C"
{
#include <melee/ft/kinds/ftCommon/forward.h>
#include <melee/lb/forward.h>

#include <melee/ft/ftcoll.h>
#include <melee/ft/kinds/ftCommon/types.h>
#include <melee/ft/types.h>
#include <melee/lb/types.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/gobj.h>
}

namespace fighter
{
	namespace
	{
		// HSD_PAD_LR is the analog trigger flag
		const HSD_Pad kShoulders = HSD_PAD_L | HSD_PAD_R;

		const Span kFree[] =
		{
			{ ftCo_MS_Wait, ftCo_MS_RunBrake },
			{ ftCo_MS_JumpF, ftCo_MS_FallAerialB },
			{ ftCo_MS_DamageFall, ftCo_MS_DamageFall },
			{ ftCo_MS_Squat, ftCo_MS_SquatRv },
			{ ftCo_MS_Guard, ftCo_MS_Guard },
		};

		// states with a valid hitstun timer
		const Span kDamage = { ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll };

		const Span kGrabbed = { ftCo_MS_CapturePulledHi, ftCo_MS_CaptureFoot };

		const Span kReeling[] =
		{
			{ ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll },
			{ ftCo_MS_DamageFall, ftCo_MS_DamageFall },
			{ ftCo_MS_DownBoundU, ftCo_MS_Furafura },
			{ ftCo_MS_ThrownF, ftCo_MS_ThrownlwWomen },
			{ ftCo_MS_FlyReflectWall, ftCo_MS_FlyReflectCeil },
			{ ftCo_MS_ThrownFF, ftCo_MS_ThrownMewtwoAir },
			{ ftCo_MS_DamageIce, ftCo_MS_DamageIceJump },
		};

		// busy states that still read buttons
		const struct
		{
			Span range;
			HSD_Pad buttons;
		} kBusy[] =
		{
			{ { ftCo_MS_KneeBend, ftCo_MS_KneeBend }, HSD_PAD_A | HSD_PAD_B | HSD_PAD_XY | HSD_PAD_Z | kShoulders },
			{ { ftCo_MS_AttackAirN, ftCo_MS_AttackAirLw }, kShoulders | HSD_PAD_Z },
			{ { ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll }, kShoulders },
		};
	}

	Fighter* find(s32 slot)
	{
		HSD_GObj* gobj = Player_GetEntity(slot);

		return gobj != NULL ? gobj::data<Fighter>(gobj) : NULL;
	}

	bool Span::holds(s32 motion) const { return motion >= first && motion <= last; }

	bool flinching(Fighter* fighter) { return fighter->x221C_b6 != 0; }

	s32 hitstun(Fighter* fighter)
	{
		if (!flinching(fighter) || !kDamage.holds(fighter->motion_id))
			return kNone;

		return static_cast<s32>(fighter->mv.co.damage.x0);
	}

	bool stunned(Fighter* fighter) { return flinching(fighter) || fighter->motion_id == ftCo_MS_GuardSetOff; }

	bool actable(Fighter* fighter)
	{
		if (stunned(fighter))
			return false;
		if (fighter->allow_interrupt)
			return true;

		for (s32 i = 0; i < ARRAY_SIZE(kFree); i++)
		{
			if (kFree[i].holds(fighter->motion_id))
				return true;
		}

		return false;
	}

	bool reeling(Fighter* fighter)
	{
		for (s32 i = 0; i < ARRAY_SIZE(kReeling); i++)
		{
			if (kReeling[i].holds(fighter->motion_id))
				return true;
		}

		return kGrabbed.holds(fighter->motion_id);
	}

	// a grabbed fighter's victim is its holder
	Fighter* grabber(Fighter* fighter)
	{
		if (fighter->victim_gobj == NULL || !kGrabbed.holds(fighter->motion_id))
			return NULL;

		return gobj::data<Fighter>(fighter->victim_gobj);
	}

	bool attacking(Fighter* fighter)
	{
		for (s32 i = 0; i < ARRAY_SIZE(fighter->x914); i++)
		{
			if (fighter->x914[i].state != HitCapsule_Disabled)
				return true;
		}

		return false;
	}

	// x43_b2 hits by rule and not position
	bool live(const HitCapsule& hit) { return hit.state != HitCapsule_Disabled && !hit.x43_b2; }

	// out of play fighters get no hit test
	bool touchable(Fighter* fighter) { return !fighter->is_sleeping && !fighter->x2219_b1; }

	// disabled means invincible
	HurtCapsuleState protection(Fighter* fighter) { return static_cast<HurtCapsuleState>(ftColl_8007B868(fighter->gobj)); }

	HSD_Pad inputs(Fighter* fighter)
	{
		for (s32 i = 0; i < ARRAY_SIZE(kBusy); i++)
		{
			if (kBusy[i].range.holds(fighter->motion_id))
				return kBusy[i].buttons;
		}

		return 0;
	}

	// ledges and walls and respawn set this
	s32 intangible(Fighter* fighter) { return fighter->x1990; }

	// attacks connect but do nothing
	s32 invincible(Fighter* fighter) { return fighter->x1994; }

	// set by move scripts
	bool scripted(Fighter* fighter) { return fighter->x1988 != HurtCapsule_Enabled; }

	s32 hang(Fighter* fighter)
	{
		if (fighter->motion_id != ftCo_MS_CliffWait)
			return kNone;

		return static_cast<s32>(fighter->mv.co.cliff.x4);
	}

	s32 regrab(Fighter* fighter) { return fighter->x2064_ledgeCooldown; }

	// another fighter holds that ledge
	bool refused(Fighter* fighter) { return fighter->x213C != kNone; }
}
