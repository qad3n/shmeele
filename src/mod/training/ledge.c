#include "ledge.h"

#include <stdio.h>

#include "config.h"
#include "fighter.h"
#include "hud.h"
#include <melee/ft/types.h>

#define kHold 60

typedef struct Slot
{
	bool taken;
	s32 frames;
} Slot;

static Slot g_slots[kHudPlayers];

// rolls and dodges protect through their script with no timer to show
static s32 writeProtection(Fighter* fighter, char* str)
{
	s32 frames = modFighterIntangible(fighter);

	if (frames > 0)
		return sprintf(str, "INTANG %d", frames);

	frames = modFighterInvincible(fighter);
	if (frames > 0)
		return sprintf(str, "INVINC %d", frames);
	if (modFighterScripted(fighter))
		return sprintf(str, "INTANG");

	return 0;
}

static s32 writeNote(Slot* slot, Fighter* fighter, char* str)
{
	s32 frames;

	if (slot->frames > 0)
		return sprintf(str, "LEDGE TAKEN");

	frames = modFighterHang(fighter);
	if (frames != kFighterNone)
		return sprintf(str, "DROP %d", frames);

	frames = modFighterRegrab(fighter);
	if (frames > 0 && fighter->ground_or_air == GA_Air)
		return sprintf(str, "REGRAB %d", frames);

	return 0;
}

bool modLedgeOn(void) { return modConfigValue(ModSettingLedge) != ModLedgeOff; }

// the game keeps the flag until landing so only its edge counts
void modLedgeUpdate(s32 player)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterFind(player);
	bool taken;

	if (fighter == NULL)
		return;

	taken = modFighterRefused(fighter);
	if (taken && !slot->taken)
		slot->frames = kHold;
	else if (slot->frames > 0)
		slot->frames--;

	slot->taken = taken;
}

bool modLedgeStatus(s32 player, char* str)
{
	Slot* slot = &g_slots[player];
	Fighter* fighter = modFighterFind(player);
	char note[kHudChars];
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

void modLedgeCreate(void)
{
	s32 i;

	for (i = 0; i < ARRAY_SIZE(g_slots); i++)
	{
		g_slots[i].taken = false;
		g_slots[i].frames = 0;
	}
}
