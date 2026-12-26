#include "ledgeinfo.h"

#include <stdio.h>

#include "debugcfg.h"
#include "fighterstate.h"
#include "hud.h"
#include <melee/ft/types.h>

#define kTakenFrames 60

typedef struct Slot
{
	bool taken;
	s32 frames;
} Slot;

static Slot g_slots[kHudPlayers];

// rolls and dodges protect through their script with no timer to show
static s32 writeProtection(Fighter* fighter, char* str)
{
	s32 frames = modFighterStateIntangibleLeft(fighter);

	if (frames > 0)
		return sprintf(str, "INTANG %d", frames);

	frames = modFighterStateInvincibleLeft(fighter);
	if (frames > 0)
		return sprintf(str, "INVINC %d", frames);
	if (modFighterStateScriptIntangible(fighter))
		return sprintf(str, "INTANG");

	return 0;
}

static s32 writeNote(Slot* slot, Fighter* fighter, char* str)
{
	s32 frames;

	if (slot->frames > 0)
		return sprintf(str, "LEDGE TAKEN");

	frames = modFighterStateHangLeft(fighter);
	if (frames != kFighterNoFrames)
		return sprintf(str, "DROP %d", frames);

	frames = modFighterStateRegrabLeft(fighter);
	if (frames > 0 && fighter->ground_or_air == GA_Air)
		return sprintf(str, "REGRAB %d", frames);

	return 0;
}

bool modLedgeInfoOn(void) { return modDebugCfgValue(ModSettingLedgeInfo) != ModLedgeInfoOff; }

// the game keeps the flag until landing so only its edge counts
void modLedgeInfoUpdate(s32 player)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterStateFind(player);
	bool taken;

	if (fighter == NULL)
		return;

	taken = modFighterStateLedgeTaken(fighter);
	if (taken && !slot->taken)
		slot->frames = kTakenFrames;
	else if (slot->frames > 0)
		slot->frames--;

	slot->taken = taken;
}

bool modLedgeInfoStatus(s32 player, char* str)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterStateFind(player);
	char note[kHudLineChars];
	s32 used;

	if (fighter == NULL)
		return false;

	used = writeProtection(fighter, str);

	if (writeNote(slot, fighter, note) != 0)
	{
		sprintf(str + used, "%s%s", used != 0 ? " " : "", note);
		return true;
	}

	return used != 0;
}

void modLedgeInfoCreate(void)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		g_slots[i].taken = false;
		g_slots[i].frames = 0;
	}
}
