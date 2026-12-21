#include "fighterstate.h"

#include <melee/ft/kinds/ftCommon/forward.h>
#include <melee/lb/forward.h>

#include <melee/ft/inlines.h>
#include <melee/ft/kinds/ftCommon/types.h>
#include <melee/ft/types.h>
#include <melee/lb/types.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/gobj.h>

/* the real shoulder bits, HSD_PAD_LR is the analog trigger flag */
#define SHOULDERS (HSD_PAD_L | HSD_PAD_R)
/* a ledge id of -1 means no occupied ledge blocked this fighter's grab */
#define NO_LEDGE -1

/* states a player can act out of, the window frame data is measured to */
static const MotionRange modFighterState_FreeStates[] = {
    { ftCo_MS_Wait, ftCo_MS_RunBrake },
    { ftCo_MS_JumpF, ftCo_MS_FallAerialB },
    { ftCo_MS_DamageFall, ftCo_MS_DamageFall },
    { ftCo_MS_Squat, ftCo_MS_SquatRv },
    { ftCo_MS_Guard, ftCo_MS_Guard },
};

/* hitstun is only counted down in these states, so its timer is only valid
 * here */
static const MotionRange modFighterState_DamageStates = {
    ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll
};

static const MotionRange modFighterState_GrabbedStates = {
    ftCo_MS_CapturePulledHi, ftCo_MS_CaptureFoot
};

/* states a hit or throw leaves a fighter in until it acts again: hit
 * reactions, tumble, knockdown, techs, shield break, wall bounces, thrown,
 * special grabs, buried, asleep and frozen */
static const MotionRange modFighterState_ReelStates[] = {
    { ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll },
    { ftCo_MS_DamageFall, ftCo_MS_DamageFall },
    { ftCo_MS_DownBoundU, ftCo_MS_Furafura },
    { ftCo_MS_ThrownF, ftCo_MS_ThrownlwWomen },
    { ftCo_MS_FlyReflectWall, ftCo_MS_FlyReflectCeil },
    { ftCo_MS_ThrownFF, ftCo_MS_ThrownMewtwoAir },
    { ftCo_MS_DamageIce, ftCo_MS_DamageIceJump },
};

/* busy states that still read some buttons, so pressing them is not wasted.
 * aerials read L R and Z for the l cancel, tumble reads L and R for the tech,
 * and jumpsquat reads everything for its jump cancel options */
static const struct {
    MotionRange range;
    HSD_Pad buttons;
} modFighterState_BusyReads[] = {
    { { ftCo_MS_KneeBend, ftCo_MS_KneeBend },
      HSD_PAD_A | HSD_PAD_B | HSD_PAD_XY | HSD_PAD_Z | SHOULDERS },
    { { ftCo_MS_AttackAirN, ftCo_MS_AttackAirLw }, SHOULDERS | HSD_PAD_Z },
    { { ftCo_MS_DamageHi1, ftCo_MS_DamageFlyRoll }, SHOULDERS },
};

Fighter* modFighterState_Get(s32 slot)
{
    HSD_GObj* gobj = Player_GetEntity(slot);

    return gobj != NULL ? GET_FIGHTER(gobj) : NULL;
}

bool modFighterState_InRange(const MotionRange* range, s32 motion)
{
    return motion >= range->first && motion <= range->last;
}

bool modFighterState_InHitstun(Fighter* fp)
{
    return fp->x221C_b6 != 0;
}

s32 modFighterState_HitstunLeft(Fighter* fp)
{
    if (!modFighterState_InHitstun(fp) ||
        !modFighterState_InRange(&modFighterState_DamageStates, fp->motion_id))
    {
        return NO_FRAMES;
    }
    return (s32) fp->mv.co.damage.x0;
}

bool modFighterState_IsStunned(Fighter* fp)
{
    return modFighterState_InHitstun(fp) ||
           fp->motion_id == ftCo_MS_GuardSetOff;
}

bool modFighterState_CanAct(Fighter* fp)
{
    s32 i;

    if (modFighterState_IsStunned(fp)) {
        return false;
    }
    if (fp->allow_interrupt) {
        return true;
    }
    for (i = 0; i < ARRAY_SIZE(modFighterState_FreeStates); i++) {
        if (modFighterState_InRange(&modFighterState_FreeStates[i],
                                    fp->motion_id))
        {
            return true;
        }
    }
    return false;
}

/* held or still in what a hit left it in, even once that may be interrupted,
 * so the fighter has not acted since */
bool modFighterState_Reeling(Fighter* fp)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modFighterState_ReelStates); i++) {
        if (modFighterState_InRange(&modFighterState_ReelStates[i],
                                    fp->motion_id))
        {
            return true;
        }
    }
    return modFighterState_InRange(&modFighterState_GrabbedStates,
                                   fp->motion_id);
}

/* a grabbed fighter's victim pointer is the one holding it */
Fighter* modFighterState_Grabber(Fighter* fp)
{
    if (fp->victim_gobj == NULL ||
        !modFighterState_InRange(&modFighterState_GrabbedStates,
                                 fp->motion_id))
    {
        return NULL;
    }
    return GET_FIGHTER(fp->victim_gobj);
}

/* any of the fighter's own hitboxes is out, grab boxes included */
bool modFighterState_HitActive(Fighter* fp)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(fp->x914); i++) {
        if (fp->x914[i].state != HitCapsule_Disabled) {
            return true;
        }
    }
    return false;
}

/* buttons the current busy state still listens to */
HSD_Pad modFighterState_BusyInputs(Fighter* fp)
{
    s32 i;

    for (i = 0; i < ARRAY_SIZE(modFighterState_BusyReads); i++) {
        if (modFighterState_InRange(&modFighterState_BusyReads[i].range,
                                    fp->motion_id))
        {
            return modFighterState_BusyReads[i].buttons;
        }
    }
    return 0;
}

/* attacks pass through, set by the ledge, walls and respawn and counted down
 * every frame, so it keeps running after letting go of the ledge */
s32 modFighterState_IntangibleLeft(Fighter* fp)
{
    return fp->x1990;
}

/* attacks connect but do nothing, set during throws and some recoveries */
s32 modFighterState_InvincibleLeft(Fighter* fp)
{
    return fp->x1994;
}

/* intangibility the current move's script turns on, as in rolls and dodges */
bool modFighterState_ScriptIntangible(Fighter* fp)
{
    return fp->x1988 != HurtCapsule_Enabled;
}

/* frames until a hanging fighter drops off on its own */
s32 modFighterState_HangLeft(Fighter* fp)
{
    if (fp->motion_id != ftCo_MS_CliffWait) {
        return NO_FRAMES;
    }
    return (s32) fp->mv.co.cliff.x4;
}

/* frames before a fighter that let go may grab a ledge again */
s32 modFighterState_RegrabLeft(Fighter* fp)
{
    return fp->x2064_ledgeCooldown;
}

/* set when a grab was refused because another fighter holds that ledge */
bool modFighterState_LedgeTaken(Fighter* fp)
{
    return fp->x213C != NO_LEDGE;
}
