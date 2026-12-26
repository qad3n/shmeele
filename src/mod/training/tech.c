#include "tech.h"

#include <melee/ft/kinds/ftCommon/forward.h>

#include <stdio.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include "flight.h"
#include "hud.h"
#include <melee/ft/fighter.h>
#include <melee/ft/types.h>

#define kHold 60
#define kNoMotion (-1)
// a press this many frames off still counts as an attempt
#define kEarly 20
#define kLate 15
// the game stamps both stick timers with this when it takes an sdi input
#define kStickSpent 254

typedef enum Attempt
{
	AttemptNone,
	AttemptCancel,
	AttemptTech,
} Attempt;

typedef struct Slot
{
	s32 motion;
	Attempt attempt;
	s32 waited;
	s32 nudges;
	f32 hitlag;
	Vec3 pos;
	s32 hold;
	char note[kHudLineChars];
} Slot;

static const MotionRange kAerials = { ftCo_MS_AttackAirN, ftCo_MS_AttackAirLw };
static const MotionRange kAerialLandings = { ftCo_MS_LandingAirN, ftCo_MS_LandingAirLw };
static const MotionRange kLanding = { ftCo_MS_Landing, ftCo_MS_Landing };
static const MotionRange kTumbles[] = {
	{ ftCo_MS_DamageFlyHi, ftCo_MS_DamageFlyRoll },
	{ ftCo_MS_DamageFall, ftCo_MS_DamageFall },
};
static const MotionRange kKnockdowns[] = {
	{ ftCo_MS_DownBoundU, ftCo_MS_DownBoundU },
	{ ftCo_MS_DownBoundD, ftCo_MS_DownBoundD },
};

static Slot g_slots[kHudPlayers];

static bool within(const MotionRange* ranges, s32 count, s32 motion)
{
	s32 i;

	for (i = 0; i < count; i++)
	{
		if (modFighterStateInRange(&ranges[i], motion))
			return true;
	}

	return false;
}

static bool tumbling(s32 motion) { return within(kTumbles, ARRAY_SIZE(kTumbles), motion); }

static void note(Slot* slot, const char* format, s32 value)
{
	sprintf(slot->note, format, value);
	slot->hold = kHold;
}

// the first frame of landing holds the same timer the game just judged
static void judgeCancel(Slot* slot, Fighter* fighter)
{
	s32 window = p_ftCommonData->xE4;
	s32 pressed = fighter->x67F;

	if (pressed < window)
		note(slot, "L-CANCEL OK %d", pressed + 1);
	else if (pressed < window + kEarly)
		note(slot, "L-CANCEL EARLY %d", pressed - window + 1);
	else
	{
		note(slot, "NO L-CANCEL", 0);
		slot->attempt = AttemptCancel;
		slot->waited = 0;
	}
}

static void judgeTech(Slot* slot, Fighter* fighter)
{
	s32 window = (s32)p_ftCommonData->x250;

	// a press inside the window only fails when another one came too soon before it
	if (fighter->x680 < window)
		note(slot, "TECH LOCKED OUT", 0);
	else if (fighter->x680 < window + kEarly)
		note(slot, "TECH EARLY %d", fighter->x680 - window + 1);
	else
	{
		note(slot, "NO TECH", 0);
		slot->attempt = AttemptTech;
		slot->waited = 0;
	}
}

// a press right after the landing turns the miss into a late one
static void waitLate(Slot* slot, Fighter* fighter)
{
	bool cancel = slot->attempt == AttemptCancel;
	s32 pressed = cancel ? fighter->x67F : fighter->x680;

	if (slot->attempt == AttemptNone)
		return;

	slot->waited++;

	if (pressed == 0)
		note(slot, cancel ? "L-CANCEL LATE %d" : "TECH LATE %d", slot->waited);

	if (pressed == 0 || slot->waited >= kLate)
		slot->attempt = AttemptNone;
}

static void trackMotion(Slot* slot, Fighter* fighter)
{
	s32 motion = fighter->motion_id;

	waitLate(slot, fighter);

	if (motion == slot->motion)
		return;

	if (modFighterStateInRange(&kAerials, slot->motion) && modFighterStateInRange(&kAerialLandings, motion))
		judgeCancel(slot, fighter);
	else if (modFighterStateInRange(&kAerials, slot->motion) && modFighterStateInRange(&kLanding, motion))
		note(slot, "AUTO CANCEL", 0);
	else if (tumbling(slot->motion) && within(kKnockdowns, ARRAY_SIZE(kKnockdowns), motion))
		judgeTech(slot, fighter);

	slot->motion = motion;
}

// both timers are only ever stamped together by an sdi that moved the fighter
static void trackNudges(Slot* slot, Fighter* fighter)
{
	f32 hitlag = fighter->dmg.x195c_hitlag_frames;
	bool moved = fighter->cur_pos.x != slot->pos.x || fighter->cur_pos.y != slot->pos.y;
	bool spent = fighter->active_timer.lstick.x == kStickSpent && fighter->active_timer.lstick.y == kStickSpent;

	if (hitlag > slot->hitlag)
		slot->nudges = 0;
	else if (modFlightPending(fighter) && moved && spent)
	{
		slot->nudges++;
		note(slot, "SDI %d", slot->nudges);
	}

	slot->hitlag = hitlag;
	slot->pos = fighter->cur_pos;
}

// what a shoulder press does in this tumble right now
static bool writeWindow(Fighter* fighter, char* str)
{
	s32 window = (s32)p_ftCommonData->x250;
	s32 lockout = p_ftCommonData->x1C;

	if (!tumbling(fighter->motion_id) || fighter->x680 >= lockout)
		return false;

	if (fighter->x680 < window && fighter->x684 >= lockout)
		sprintf(str, "TECH OPEN %d", window - fighter->x680);
	else
		sprintf(str, "TECH LOCKED %d", lockout - fighter->x680);

	return true;
}

// a meteor launch can be cancelled once its own wait is over and it still falls
static bool writeMeteor(Fighter* fighter, char* str)
{
	const struct ftCommon_MotionVars_damage* damage = &fighter->mv.co.damage;

	if (modFighterStateHitstunLeft(fighter) == kFighterNoFrames || !damage->x1A || fighter->x8c_kb_vel.y >= 0.0f)
		return false;

	if (damage->x1B != 0)
		sprintf(str, "METEOR WAIT %d", damage->x1B);
	else
		sprintf(str, "METEOR CANCEL");

	return true;
}

bool modTechOn(void) { return modDebugCfgValue(ModSettingTech) != ModTechOff; }

void modTechUpdate(s32 player)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterStateFind(player);

	if (fighter == NULL)
		return;

	if (slot->hold > 0)
		slot->hold--;

	trackMotion(slot, fighter);
	trackNudges(slot, fighter);
}

bool modTechStatus(s32 player, char* str)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterStateFind(player);

	if (fighter == NULL)
		return false;
	if (writeMeteor(fighter, str) || writeWindow(fighter, str))
		return true;
	if (slot->hold == 0)
		return false;

	sprintf(str, "%s", slot->note);
	return true;
}

void modTechCreate(void)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		Slot* slot = &g_slots[i];

		slot->motion = kNoMotion;
		slot->attempt = AttemptNone;
		slot->nudges = 0;
		slot->hitlag = 0.0f;
		slot->hold = 0;
	}
}
