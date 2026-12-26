#include "framedata.h"

#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include "hud.h"
#include <melee/ft/types.h>

#define kNoFrame (-1)
#define kExchangeLimit 300
// an airdodge this soon after jumpsquat is a wavedash
#define kWavedashWindow 3
// these digits keep the longest summary inside a hud line
#define kFrameCap 999
#define kAdvantageCap 99
#define kAdvantageHold 180

typedef enum Advantage
{
	AdvantageNone,
	AdvantageOnHit,
	AdvantageOnShield,
} Advantage;

typedef struct StateName
{
	MotionRange range;
	const char* name;
} StateName;

typedef struct Slot
{
	bool actable;
	bool wasActable;
	bool wasStunned;
	s32 motion;
	s32 motionFrame;
	s32 prevMotion;
	s32 airFrames;
	s32 dodgeFrames;
	bool moving;
	s32 moveFrame;
	s32 firstActive;
	s32 lastActive;
	s32 summaryFirst;
	s32 summaryLast;
	s32 summaryFaf;
	bool summarized;
	Advantage advantageKind;
	s32 advantage;
	s32 advantageAge;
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
static const StateName kStateNames[] = {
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

static bool full(void) { return modDebugCfgValue(ModSettingFrameData) == ModFrameDataFull; }

static const char* nameOf(Slot* slot, s32 motion)
{
	s32 i;

	if (motion == ftCo_MS_LandingFallSpecial)
	{
		if (slot->prevMotion != ftCo_MS_EscapeAir)
			return "LANDING";

		return slot->dodgeFrames <= kWavedashWindow ? "WAVEDASH" : "WAVELAND";
	}

	if (motion >= ftCo_MS_Count)
		return "SPECIAL";

	for (i = 0; i < ARRAY_SIZE(kStateNames); i++)
	{
		if (modFighterStateInRange(&kStateNames[i].range, motion))
			return kStateNames[i].name;
	}

	return NULL;
}

// hitlag frames do not count and the first frame of a state is frame 1
static void trackState(Slot* slot, Fighter* fighter)
{
	if (fighter->motion_id != slot->motion)
	{
		if (fighter->motion_id == ftCo_MS_EscapeAir)
			slot->dodgeFrames = slot->airFrames;

		if (slot->motion == ftCo_MS_KneeBend)
			slot->airFrames = 0;

		slot->prevMotion = slot->motion;
		slot->motion = fighter->motion_id;
		slot->motionFrame = 0;
	}

	if (fighter->dmg.x195c_hitlag_frames <= 0.0f)
	{
		slot->motionFrame++;
		slot->airFrames++;
	}
}

static void trackMove(Slot* slot, Fighter* fighter)
{
	if (modFighterStateStunned(fighter))
		slot->moving = false;
	else if (!slot->actable && !slot->moving && slot->wasActable)
	{
		slot->moving = true;
		slot->moveFrame = 0;
		slot->firstActive = kNoFrame;
		slot->lastActive = kNoFrame;
	}

	if (!slot->moving)
		return;

	if (fighter->dmg.x195c_hitlag_frames <= 0.0f && slot->moveFrame < kFrameCap)
		slot->moveFrame++;

	if (modFighterStateHitActive(fighter))
	{
		if (slot->firstActive == kNoFrame)
			slot->firstActive = slot->moveFrame;

		slot->lastActive = slot->moveFrame;
	}

	if (slot->actable)
	{
		slot->moving = false;
		slot->summaryFirst = slot->firstActive;
		slot->summaryLast = slot->lastActive;
		slot->summaryFaf = slot->moveFrame;
		slot->summarized = true;
	}
}

static s32 findAttacker(s32 defender, Fighter* target)
{
	s32 source = target->dmg.x18c4_source_ply;
	s32 found = kFighterNoPlayer;
	s32 i;

	if (modFighterStateInHitstun(target) && source >= 0 && source < kHudPlayers && source != defender && modFighterStateFind(source) != NULL)
		return source;

	// a shield hit carries no source so it must be the one player mid move
	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		if (i == defender || !g_slots[i].moving)
			continue;
		if (found != kFighterNoPlayer)
			return kFighterNoPlayer;

		found = i;
	}

	return found;
}

static void startExchange(s32 defender, Fighter* target)
{
	Exchange* exchange = &g_exchange;
	s32 attacker = findAttacker(defender, target);

	exchange->defender = kFighterNoPlayer;

	if (attacker == kFighterNoPlayer)
		return;

	exchange->defender = defender;
	exchange->attacker = attacker;
	exchange->frame = 0;
	exchange->defenderFree = kNoFrame;
	exchange->attackerFree = g_slots[attacker].actable ? 0 : kNoFrame;
	exchange->kind = modFighterStateInHitstun(target) ? AdvantageOnHit : AdvantageOnShield;
}

// advantage is how many frames sooner the attacker can act than the target
static void trackExchange(void)
{
	Exchange* exchange = &g_exchange;
	Slot* attacker;

	if (exchange->defender == kFighterNoPlayer)
		return;

	if (modFighterStateFind(exchange->attacker) == NULL || modFighterStateFind(exchange->defender) == NULL || ++exchange->frame > kExchangeLimit)
	{
		exchange->defender = kFighterNoPlayer;
		return;
	}

	if (exchange->defenderFree == kNoFrame && !g_slots[exchange->defender].wasStunned)
		exchange->defenderFree = exchange->frame;

	if (exchange->attackerFree == kNoFrame && g_slots[exchange->attacker].actable)
		exchange->attackerFree = exchange->frame;

	if (exchange->defenderFree == kNoFrame || exchange->attackerFree == kNoFrame)
		return;

	attacker = &g_slots[exchange->attacker];
	attacker->advantage = MIN(exchange->defenderFree - exchange->attackerFree, kAdvantageCap);
	attacker->advantageKind = exchange->kind;
	attacker->advantageAge = 0;
	exchange->defender = kFighterNoPlayer;
}

static void reset(Slot* slot)
{
	slot->actable = true;
	slot->wasActable = true;
	slot->wasStunned = false;
	slot->motion = kNoFrame;
	slot->prevMotion = kNoFrame;
	slot->motionFrame = 0;
	slot->airFrames = kWavedashWindow + 1;
	slot->dodgeFrames = kWavedashWindow + 1;
	slot->moving = false;
	slot->summarized = false;
	slot->advantageKind = AdvantageNone;
	slot->advantageAge = kAdvantageHold;
}

bool modFrameDataOn(void) { return modDebugCfgValue(ModSettingFrameData) != ModFrameDataOff; }

bool modFrameDataStatus(s32 player, char* str)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterStateFind(player);
	const char* name;
	s32 left;
	s32 used;

	if (fighter == NULL)
		return false;

	name = nameOf(slot, fighter->motion_id);
	left = modFighterStateHitstunLeft(fighter);
	if (!slot->actable && left != kFighterNoFrames)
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

	if (slot->summaryFirst == kNoFrame)
		used = sprintf(str, "FAF %d", slot->summaryFaf);
	else if (slot->summaryFirst == slot->summaryLast)
		used = sprintf(str, "HIT %d FAF %d", slot->summaryFirst, slot->summaryFaf);
	else
		used = sprintf(str, "HIT %d-%d FAF %d", slot->summaryFirst, slot->summaryLast, slot->summaryFaf);

	if (slot->advantageKind != AdvantageNone && slot->advantageAge < kAdvantageHold)
		sprintf(str + used, " %s%d %s", slot->advantage >= 0 ? kHudPlus : "", slot->advantage, slot->advantageKind == AdvantageOnHit ? "HIT" : "SHIELD");

	return true;
}

// the exchange reads flags every slot refreshed this frame so it waits for the last slot
void modFrameDataUpdate(s32 player)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterStateFind(player);

	if (fighter != NULL && modHudInMatch(player))
	{
		bool stunned = modFighterStateStunned(fighter);

		slot->actable = modFighterStateActable(fighter);
		trackState(slot, fighter);
		trackMove(slot, fighter);

		if (full() && stunned && !slot->wasStunned)
			startExchange(player, fighter);

		slot->wasStunned = stunned;
		slot->wasActable = slot->actable;

		if (slot->advantageAge < kAdvantageHold)
			slot->advantageAge++;
	}

	if (player == kHudPlayers - 1 && full())
		trackExchange();
}

void modFrameDataCreate(void)
{
	s32 i;

	g_exchange.defender = kFighterNoPlayer;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
		reset(&g_slots[i]);
}
