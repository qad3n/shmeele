#include "frames.h"

#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include "config.h"
#include "fighter.h"
#include "hud.h"
#include <melee/ft/types.h>

#define kNone (-1)
#define kLimit 300
// an airdodge this soon after jumpsquat is a wavedash
#define kWavedash 3
// these digits keep the longest summary inside a hud line
#define kFrameCap 999
#define kAdvantageCap 99
#define kHold 180

typedef enum Advantage
{
	AdvantageNone,
	AdvantageHit,
	AdvantageShield,
} Advantage;

typedef struct State
{
	MotionRange range;
	const char* name;
} State;

typedef struct Slot
{
	bool actable;
	bool wasActable;
	bool stunned;
	s32 motion;
	s32 motionFrame;
	s32 previous;
	s32 airborne;
	s32 dodge;
	bool moving;
	s32 moveFrame;
	s32 first;
	s32 last;
	s32 summaryFirst;
	s32 summaryLast;
	s32 faf;
	bool summarized;
	Advantage kind;
	s32 advantage;
	s32 age;
} Slot;

typedef struct Exchange
{
	s32 defender;
	s32 attacker;
	s32 frame;
	s32 defenderFree;
	s32 attackerFree;
	Advantage kind;
} Exchange;

// the first match wins
static const State kStates[] = {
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

static Slot g_slots[kHudPlayers];
static Exchange g_exchange;

static bool full(void) { return modConfigValue(ModSettingFrames) == ModFramesFull; }

static const char* label(Slot* slot, s32 motion)
{
	s32 i;

	if (motion == ftCo_MS_LandingFallSpecial)
	{
		if (slot->previous != ftCo_MS_EscapeAir)
			return "LANDING";

		return slot->dodge <= kWavedash ? "WAVEDASH" : "WAVELAND";
	}

	if (motion >= ftCo_MS_Count)
		return "SPECIAL";

	for (i = 0; i < ARRAY_SIZE(kStates); i++)
	{
		if (modFighterWithin(&kStates[i].range, motion))
			return kStates[i].name;
	}

	return NULL;
}

// hitlag frames do not count and the first frame of a state is frame 1
static void trackState(Slot* slot, Fighter* fighter)
{
	if (fighter->motion_id != slot->motion)
	{
		if (fighter->motion_id == ftCo_MS_EscapeAir)
			slot->dodge = slot->airborne;

		if (slot->motion == ftCo_MS_KneeBend)
			slot->airborne = 0;

		slot->previous = slot->motion;
		slot->motion = fighter->motion_id;
		slot->motionFrame = 0;
	}

	if (fighter->dmg.x195c_hitlag_frames <= 0.0f)
	{
		slot->motionFrame++;
		slot->airborne++;
	}
}

static void trackMove(Slot* slot, Fighter* fighter)
{
	if (modFighterStunned(fighter))
		slot->moving = false;
	else if (!slot->actable && !slot->moving && slot->wasActable)
	{
		slot->moving = true;
		slot->moveFrame = 0;
		slot->first = kNone;
		slot->last = kNone;
	}

	if (!slot->moving)
		return;

	if (fighter->dmg.x195c_hitlag_frames <= 0.0f && slot->moveFrame < kFrameCap)
		slot->moveFrame++;

	if (modFighterAttacking(fighter))
	{
		if (slot->first == kNone)
			slot->first = slot->moveFrame;

		slot->last = slot->moveFrame;
	}

	if (slot->actable)
	{
		slot->moving = false;
		slot->summaryFirst = slot->first;
		slot->summaryLast = slot->last;
		slot->faf = slot->moveFrame;
		slot->summarized = true;
	}
}

static s32 find(s32 defender, Fighter* target)
{
	s32 source = target->dmg.x18c4_source_ply;
	s32 found = kFighterNobody;
	s32 i;

	if (modFighterFlinching(target) && source >= 0 && source < kHudPlayers && source != defender && modFighterFind(source) != NULL)
		return source;

	// a shield hit carries no source so it must be the one player mid move
	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		if (i == defender || !g_slots[i].moving)
			continue;
		if (found != kFighterNobody)
			return kFighterNobody;

		found = i;
	}

	return found;
}

static void begin(s32 defender, Fighter* target)
{
	Exchange* exchange = &g_exchange;
	s32 attacker = find(defender, target);

	exchange->defender = kFighterNobody;

	if (attacker == kFighterNobody)
		return;

	exchange->defender = defender;
	exchange->attacker = attacker;
	exchange->frame = 0;
	exchange->defenderFree = kNone;
	exchange->attackerFree = g_slots[attacker].actable ? 0 : kNone;
	exchange->kind = modFighterFlinching(target) ? AdvantageHit : AdvantageShield;
}

// advantage is how many frames sooner the attacker can act than the target
static void trackExchange(void)
{
	Exchange* exchange = &g_exchange;
	Slot* attacker;

	if (exchange->defender == kFighterNobody)
		return;

	if (modFighterFind(exchange->attacker) == NULL || modFighterFind(exchange->defender) == NULL || ++exchange->frame > kLimit)
	{
		exchange->defender = kFighterNobody;
		return;
	}

	if (exchange->defenderFree == kNone && !g_slots[exchange->defender].stunned)
		exchange->defenderFree = exchange->frame;

	if (exchange->attackerFree == kNone && g_slots[exchange->attacker].actable)
		exchange->attackerFree = exchange->frame;

	if (exchange->defenderFree == kNone || exchange->attackerFree == kNone)
		return;

	attacker = &g_slots[exchange->attacker];
	attacker->advantage = MIN(exchange->defenderFree - exchange->attackerFree, kAdvantageCap);
	attacker->kind = exchange->kind;
	attacker->age = 0;
	exchange->defender = kFighterNobody;
}

static void reset(Slot* slot)
{
	slot->actable = true;
	slot->wasActable = true;
	slot->stunned = false;
	slot->motion = kNone;
	slot->previous = kNone;
	slot->motionFrame = 0;
	slot->airborne = kWavedash + 1;
	slot->dodge = kWavedash + 1;
	slot->moving = false;
	slot->summarized = false;
	slot->kind = AdvantageNone;
	slot->age = kHold;
}

bool modFramesOn(void) { return modConfigValue(ModSettingFrames) != ModFramesOff; }

bool modFramesStatus(s32 player, char* str)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterFind(player);
	const char* name;
	s32 left;
	s32 used;

	if (fighter == NULL)
		return false;

	name = label(slot, fighter->motion_id);
	left = modFighterHitstun(fighter);
	if (!slot->actable && left != kFighterNone)
	{
		sprintf(str, "HITSTUN %d", left);
		return true;
	}

	if (!slot->actable && name != NULL)
	{
		sprintf(str, "%s %d", name, slot->motionFrame);
		return true;
	}

	if (!slot->summarized)
		return false;

	if (slot->summaryFirst == kNone)
		used = sprintf(str, "FAF %d", slot->faf);
	else if (slot->summaryFirst == slot->summaryLast)
		used = sprintf(str, "HIT %d FAF %d", slot->summaryFirst, slot->faf);
	else
		used = sprintf(str, "HIT %d-%d FAF %d", slot->summaryFirst, slot->summaryLast, slot->faf);

	if (slot->kind != AdvantageNone && slot->age < kHold)
		sprintf(str + used, " %s%d %s", slot->advantage >= 0 ? kHudPlus : "", slot->advantage, slot->kind == AdvantageHit ? "HIT" : "SHIELD");

	return true;
}

// the exchange reads flags every slot refreshed this frame so it waits for the last slot
void modFramesUpdate(s32 player)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterFind(player);

	if (fighter != NULL && modHudPlaying(player))
	{
		bool stunned = modFighterStunned(fighter);

		slot->actable = modFighterActable(fighter);
		trackState(slot, fighter);
		trackMove(slot, fighter);

		if (full() && stunned && !slot->stunned)
			begin(player, fighter);

		slot->stunned = stunned;
		slot->wasActable = slot->actable;

		if (slot->age < kHold)
			slot->age++;
	}

	if (player == kHudPlayers - 1 && full())
		trackExchange();
}

void modFramesCreate(void)
{
	s32 i;

	g_exchange.defender = kFighterNobody;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
		reset(&g_slots[i]);
}
