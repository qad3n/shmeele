#include "fighterstate.h"

#include <melee/ft/kinds/ftCommon/forward.h>
#include <melee/lb/forward.h>

#include <melee/ft/ftcoll.h>
#include <melee/ft/inlines.h>
#include <melee/ft/kinds/ftCommon/types.h>
#include <melee/ft/types.h>
#include <melee/lb/types.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/gobj.h>

// HSD_PAD_LR is the analog trigger flag and not the shoulder bits
#define kShoulders (HSD_PAD_L | HSD_PAD_R)
#define kNoLedge (-1)

static const MotionRange kFreeStates[] = {
	{ ftCo_MS_Wait, ftCo_MS_RunBrake },
	{ ftCo_MS_JumpF, ftCo_MS_FallAerialB },
	{ ftCo_MS_DamageFall, ftCo_MS_DamageFall },
	{ ftCo_MS_Squat, ftCo_MS_SquatRv },
	{ ftCo_MS_Guard, ftCo_MS_Guard },
};

// the hitstun timer is only valid in these states
static const MotionRange kDamageStates = { ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll };

static const MotionRange kGrabbedStates = { ftCo_MS_CapturePulledHi, ftCo_MS_CaptureFoot };

static const MotionRange kReelStates[] = {
	{ ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll },
	{ ftCo_MS_DamageFall, ftCo_MS_DamageFall },
	{ ftCo_MS_DownBoundU, ftCo_MS_Furafura },
	{ ftCo_MS_ThrownF, ftCo_MS_ThrownlwWomen },
	{ ftCo_MS_FlyReflectWall, ftCo_MS_FlyReflectCeil },
	{ ftCo_MS_ThrownFF, ftCo_MS_ThrownMewtwoAir },
	{ ftCo_MS_DamageIce, ftCo_MS_DamageIceJump },
};

// aerials read the shoulders and Z for the l cancel and tumble reads the shoulders for the tech
static const struct
{
	MotionRange range;
	HSD_Pad buttons;
} kBusyReads[] = {
	{ { ftCo_MS_KneeBend, ftCo_MS_KneeBend }, HSD_PAD_A | HSD_PAD_B | HSD_PAD_XY | HSD_PAD_Z | kShoulders },
	{ { ftCo_MS_AttackAirN, ftCo_MS_AttackAirLw }, kShoulders | HSD_PAD_Z },
	{ { ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll }, kShoulders },
};

Fighter* modFighterStateFind(s32 slot)
{
	HSD_GObj* gobj = Player_GetEntity(slot);

	return gobj != NULL ? GET_FIGHTER(gobj) : NULL;
}

bool modFighterStateInRange(const MotionRange* range, s32 motion) { return motion >= range->first && motion <= range->last; }

bool modFighterStateInHitstun(Fighter* fighter) { return fighter->x221C_b6 != 0; }

s32 modFighterStateHitstunLeft(Fighter* fighter)
{
	if (!modFighterStateInHitstun(fighter) || !modFighterStateInRange(&kDamageStates, fighter->motion_id))
		return kFighterNoFrames;

	return (s32)fighter->mv.co.damage.x0;
}

bool modFighterStateStunned(Fighter* fighter) { return modFighterStateInHitstun(fighter) || fighter->motion_id == ftCo_MS_GuardSetOff; }

bool modFighterStateActable(Fighter* fighter)
{
	s32 i;

	if (modFighterStateStunned(fighter))
		return false;
	if (fighter->allow_interrupt)
		return true;

	for (i = 0; i < ARRAY_SIZE(kFreeStates); i++)
	{
		if (modFighterStateInRange(&kFreeStates[i], fighter->motion_id))
			return true;
	}

	return false;
}

bool modFighterStateReeling(Fighter* fighter)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kReelStates); i++)
	{
		if (modFighterStateInRange(&kReelStates[i], fighter->motion_id))
			return true;
	}

	return modFighterStateInRange(&kGrabbedStates, fighter->motion_id);
}

// the victim pointer of a grabbed fighter is the one holding it
Fighter* modFighterStateGrabber(Fighter* fighter)
{
	if (fighter->victim_gobj == NULL || !modFighterStateInRange(&kGrabbedStates, fighter->motion_id))
		return NULL;

	return GET_FIGHTER(fighter->victim_gobj);
}

bool modFighterStateHitActive(Fighter* fighter)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(fighter->x914); i++)
	{
		if (fighter->x914[i].state != HitCapsule_Disabled)
			return true;
	}

	return false;
}

// a flagged capsule hits by rule and not by where it is
bool modFighterStateHitLive(const HitCapsule* hit) { return hit->state != HitCapsule_Disabled && !hit->x43_b2; }

// the game runs no hit test on a fighter that is out of play
bool modFighterStateTouchable(Fighter* fighter) { return !fighter->is_sleeping && !fighter->x2219_b1; }

// a disabled hurtbox state is how the game spells invincible
HurtCapsuleState modFighterStateProtection(Fighter* fighter) { return ftColl_8007B868(fighter->gobj); }

HSD_Pad modFighterStateBusyInputs(Fighter* fighter)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(kBusyReads); i++)
	{
		if (modFighterStateInRange(&kBusyReads[i].range, fighter->motion_id))
			return kBusyReads[i].buttons;
	}

	return 0;
}

// set by ledges and walls and respawn and it keeps counting after letting go
s32 modFighterStateIntangibleLeft(Fighter* fighter) { return fighter->x1990; }

// attacks connect but do nothing
s32 modFighterStateInvincibleLeft(Fighter* fighter) { return fighter->x1994; }

// turned on by move scripts as in rolls and dodges
bool modFighterStateScriptIntangible(Fighter* fighter) { return fighter->x1988 != HurtCapsule_Enabled; }

s32 modFighterStateHangLeft(Fighter* fighter)
{
	if (fighter->motion_id != ftCo_MS_CliffWait)
		return kFighterNoFrames;

	return (s32)fighter->mv.co.cliff.x4;
}

s32 modFighterStateRegrabLeft(Fighter* fighter) { return fighter->x2064_ledgeCooldown; }

// set when a grab was refused because another fighter holds that ledge
bool modFighterStateLedgeTaken(Fighter* fighter) { return fighter->x213C != kNoLedge; }
