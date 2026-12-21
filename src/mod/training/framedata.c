#include "framedata.h"

#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include "hud.h"
#include <melee/ft/types.h>

#define NO_FRAME -1
#define NO_PLAYER -1
/* an exchange nobody recovers from in five seconds is not worth reporting */
#define EXCHANGE_LIMIT 300
/* an airdodge this soon after leaving jumpsquat is a wavedash */
#define WAVEDASH_WINDOW 3
/* three digits per count keep the longest summary inside a hud line */
#define FRAME_CAP 999
/* a fresh advantage rides along with the move summary this long */
#define ADVANTAGE_HOLD 180

typedef enum Advantage {
    Advantage_None,
    Advantage_OnHit,
    Advantage_OnShield,
} Advantage;

typedef struct StateName {
    MotionRange range;
    const char* name;
} StateName;

typedef struct FrameSlot {
    bool is_free;
    bool was_free;
    bool was_stunned;
    s32 motion;
    s32 motion_frame;
    s32 prev_motion;
    s32 air_frames;
    s32 dodge_air_frames;
    bool in_move;
    s32 move_frame;
    s32 first_active;
    s32 last_active;
    s32 summary_first;
    s32 summary_last;
    s32 summary_faf;
    bool has_summary;
    Advantage advantage_kind;
    s32 advantage;
    s32 advantage_age;
} FrameSlot;

typedef struct Exchange {
    s32 defender;
    s32 attacker;
    s32 frame;
    s32 defender_free;
    s32 attacker_free;
    Advantage kind;
} Exchange;

/* the names players use for each common state, first match wins */
static const StateName modFrameData_StateNames[] = {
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
    { { ftCo_MS_CliffEscapeSlow, ftCo_MS_CliffEscapeSlow },
      "LEDGE ROLL SLOW" },
    { { ftCo_MS_CliffEscapeQuick, ftCo_MS_CliffEscapeQuick }, "LEDGE ROLL" },
    { { ftCo_MS_CliffJumpSlow1, ftCo_MS_CliffJumpSlow2 }, "LEDGE JUMP SLOW" },
    { { ftCo_MS_CliffJumpQuick1, ftCo_MS_CliffJumpQuick2 }, "LEDGE JUMP" },
    { { ftCo_MS_Rebirth, ftCo_MS_RebirthWait }, "RESPAWN" },
};

static FrameSlot modFrameData_Slots[HUD_PLAYERS];
static Exchange modFrameData_Exchange;

bool modFrameData_IsOn(void)
{
    return modDebugCfg_Get(ModSetting_FrameData) != ModFrameData_Off;
}

static bool modFrameData_IsFull(void)
{
    return modDebugCfg_Get(ModSetting_FrameData) == ModFrameData_Full;
}

static const char* modFrameData_StateName(FrameSlot* slot, s32 motion)
{
    s32 i;

    if (motion == ftCo_MS_LandingFallSpecial) {
        if (slot->prev_motion != ftCo_MS_EscapeAir) {
            return "LANDING";
        }
        return slot->dodge_air_frames <= WAVEDASH_WINDOW ? "WAVEDASH"
                                                         : "WAVELAND";
    }
    if (motion >= ftCo_MS_Count) {
        return "SPECIAL";
    }
    for (i = 0; i < ARRAY_SIZE(modFrameData_StateNames); i++) {
        if (modFighterState_InRange(&modFrameData_StateNames[i].range, motion))
        {
            return modFrameData_StateNames[i].name;
        }
    }
    return NULL;
}

/* frames are counted the way frame data is quoted, hitlag frames do not count
 * and the first frame of a state or move is frame 1 */
static void modFrameData_TrackState(FrameSlot* slot, Fighter* fp)
{
    if (fp->motion_id != slot->motion) {
        if (fp->motion_id == ftCo_MS_EscapeAir) {
            slot->dodge_air_frames = slot->air_frames;
        }
        if (slot->motion == ftCo_MS_KneeBend) {
            slot->air_frames = 0;
        }
        slot->prev_motion = slot->motion;
        slot->motion = fp->motion_id;
        slot->motion_frame = 0;
    }
    if (fp->dmg.x195c_hitlag_frames <= 0.0f) {
        slot->motion_frame++;
        slot->air_frames++;
    }
}

static void modFrameData_TrackMove(FrameSlot* slot, Fighter* fp)
{
    if (modFighterState_IsStunned(fp)) {
        slot->in_move = false;
    } else if (!slot->is_free && !slot->in_move && slot->was_free) {
        slot->in_move = true;
        slot->move_frame = 0;
        slot->first_active = NO_FRAME;
        slot->last_active = NO_FRAME;
    }
    if (!slot->in_move) {
        return;
    }
    if (fp->dmg.x195c_hitlag_frames <= 0.0f && slot->move_frame < FRAME_CAP) {
        slot->move_frame++;
    }
    if (modFighterState_HitActive(fp)) {
        if (slot->first_active == NO_FRAME) {
            slot->first_active = slot->move_frame;
        }
        slot->last_active = slot->move_frame;
    }
    if (slot->is_free) {
        slot->in_move = false;
        slot->summary_first = slot->first_active;
        slot->summary_last = slot->last_active;
        slot->summary_faf = slot->move_frame;
        slot->has_summary = true;
    }
}

static s32 modFrameData_FindAttacker(s32 defender, Fighter* defender_fp)
{
    s32 source = defender_fp->dmg.x18c4_source_ply;
    s32 found = NO_PLAYER;
    s32 i;

    if (modFighterState_InHitstun(defender_fp) && source >= 0 &&
        source < HUD_PLAYERS && source != defender &&
        modFighterState_Get(source) != NULL)
    {
        return source;
    }
    /* a shield hit carries no source, so it must be the one player mid move */
    for (i = 0; i < ARRAY_SIZE(modFrameData_Slots); i++) {
        if (i == defender || !modFrameData_Slots[i].in_move) {
            continue;
        }
        if (found != NO_PLAYER) {
            return NO_PLAYER;
        }
        found = i;
    }
    return found;
}

static void modFrameData_StartExchange(s32 defender, Fighter* defender_fp)
{
    Exchange* ex = &modFrameData_Exchange;
    s32 attacker = modFrameData_FindAttacker(defender, defender_fp);

    ex->defender = NO_PLAYER;
    if (attacker == NO_PLAYER) {
        return;
    }
    ex->defender = defender;
    ex->attacker = attacker;
    ex->frame = 0;
    ex->defender_free = NO_FRAME;
    ex->attacker_free = modFrameData_Slots[attacker].is_free ? 0 : NO_FRAME;
    ex->kind = modFighterState_InHitstun(defender_fp) ? Advantage_OnHit
                                                      : Advantage_OnShield;
}

/* advantage is how many frames sooner the attacker can act than the target */
static void modFrameData_TrackExchange(void)
{
    Exchange* ex = &modFrameData_Exchange;
    FrameSlot* attacker;

    if (ex->defender == NO_PLAYER) {
        return;
    }
    if (modFighterState_Get(ex->attacker) == NULL ||
        modFighterState_Get(ex->defender) == NULL ||
        ++ex->frame > EXCHANGE_LIMIT)
    {
        ex->defender = NO_PLAYER;
        return;
    }
    if (ex->defender_free == NO_FRAME &&
        !modFrameData_Slots[ex->defender].was_stunned)
    {
        ex->defender_free = ex->frame;
    }
    if (ex->attacker_free == NO_FRAME &&
        modFrameData_Slots[ex->attacker].is_free)
    {
        ex->attacker_free = ex->frame;
    }
    if (ex->defender_free == NO_FRAME || ex->attacker_free == NO_FRAME) {
        return;
    }
    attacker = &modFrameData_Slots[ex->attacker];
    attacker->advantage = ex->defender_free - ex->attacker_free;
    attacker->advantage_kind = ex->kind;
    attacker->advantage_age = 0;
    ex->defender = NO_PLAYER;
}

/* while busy the state and its frame, otherwise the last move's summary with
 * the advantage it just earned */
bool modFrameData_Status(s32 hud_idx, char* str)
{
    FrameSlot* slot = &modFrameData_Slots[hud_idx];
    Fighter* fp = modFighterState_Get(hud_idx);
    const char* name;
    s32 left;
    s32 used;

    if (fp == NULL) {
        return false;
    }
    name = modFrameData_StateName(slot, fp->motion_id);
    left = modFighterState_HitstunLeft(fp);
    if (!slot->is_free && left != NO_FRAMES) {
        sprintf(str, "HITSTUN %d", left);
        return true;
    }
    if (!slot->is_free && name != NULL) {
        sprintf(str, "%s %d", name, slot->motion_frame);
        return true;
    }
    if (!slot->has_summary) {
        return false;
    }
    if (slot->summary_first == NO_FRAME) {
        used = sprintf(str, "FAF %d", slot->summary_faf);
    } else if (slot->summary_first == slot->summary_last) {
        used = sprintf(str, "HIT %d FAF %d", slot->summary_first,
                       slot->summary_faf);
    } else {
        used = sprintf(str, "HIT %d-%d FAF %d", slot->summary_first,
                       slot->summary_last, slot->summary_faf);
    }
    if (slot->advantage_kind != Advantage_None &&
        slot->advantage_age < ADVANTAGE_HOLD)
    {
        sprintf(str + used, " %s%d %s", slot->advantage >= 0 ? HUD_PLUS : "",
                slot->advantage,
                slot->advantage_kind == Advantage_OnHit ? "HIT" : "SHIELD");
    }
    return true;
}

/* the exchange runs once per frame after the last slot, since it reads the
 * flags every slot refreshed this frame */
void modFrameData_Update(s32 hud_idx)
{
    FrameSlot* slot = &modFrameData_Slots[hud_idx];
    Fighter* fp = modFighterState_Get(hud_idx);
    bool stunned;

    if (fp != NULL && modHud_PlayerInMatch(hud_idx)) {
        stunned = modFighterState_IsStunned(fp);
        slot->is_free = modFighterState_CanAct(fp);
        modFrameData_TrackState(slot, fp);
        modFrameData_TrackMove(slot, fp);
        if (modFrameData_IsFull() && stunned && !slot->was_stunned) {
            modFrameData_StartExchange(hud_idx, fp);
        }
        slot->was_stunned = stunned;
        slot->was_free = slot->is_free;
        if (slot->advantage_age < ADVANTAGE_HOLD) {
            slot->advantage_age++;
        }
    }
    if (hud_idx == HUD_PLAYERS - 1 && modFrameData_IsFull()) {
        modFrameData_TrackExchange();
    }
}

static void modFrameData_ResetSlot(FrameSlot* slot)
{
    slot->is_free = true;
    slot->was_free = true;
    slot->was_stunned = false;
    slot->motion = NO_FRAME;
    slot->prev_motion = NO_FRAME;
    slot->motion_frame = 0;
    slot->air_frames = WAVEDASH_WINDOW + 1;
    slot->dodge_air_frames = WAVEDASH_WINDOW + 1;
    slot->in_move = false;
    slot->has_summary = false;
    slot->advantage_kind = Advantage_None;
    slot->advantage_age = ADVANTAGE_HOLD;
}

void modFrameData_Create(void)
{
    s32 i;

    modFrameData_Exchange.defender = NO_PLAYER;
    for (i = 0; i < ARRAY_SIZE(modFrameData_Slots); i++) {
        modFrameData_ResetSlot(&modFrameData_Slots[i]);
    }
}
