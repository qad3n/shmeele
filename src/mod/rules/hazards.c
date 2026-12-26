#include "hazards.h"

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/log.h>
#include <mod/core/versus.h>
#include <mod/stages/loader.h>
#include <mod/stages/prefs.h>

#define STAGE_BIT(kind) (1U << (kind))

// set bits turn hazards off so fresh saves keep vanilla hazards
#define kGlobal (1U << 31)
#define kBits 31

static const u32 kSupported = STAGE_BIT(St_Kind_Izumi) | STAGE_BIT(St_Kind_PStadium) | STAGE_BIT(St_Kind_Castle) | STAGE_BIT(St_Kind_Kongo) | STAGE_BIT(St_Kind_Zebes) | STAGE_BIT(St_Kind_Corneria) | STAGE_BIT(St_Kind_Story) | STAGE_BIT(St_Kind_Onett) | STAGE_BIT(St_Kind_Garden) | STAGE_BIT(St_Kind_Kraid) | STAGE_BIT(St_Kind_Greens) | STAGE_BIT(St_Kind_Fourside) | STAGE_BIT(St_Kind_Inishie2) | STAGE_BIT(St_Kind_Venom) | STAGE_BIT(St_Kind_Flatzone) | STAGE_BIT(St_Kind_OldPupupu);

static u32* bits(void) { return &gmMainLib_GetGamePrefs()->stage_hazards_off; }

static void store(u32 bit, bool set)
{
	if (set)
		*bits() |= bit;
	else
		*bits() &= ~bit;
}

bool modHazardsEnabled(void) { return !(*bits() & kGlobal); }

void modHazardsSetEnabled(bool enabled)
{
	modLogInfo("stage hazards set %s", enabled ? "on" : "off");
	store(kGlobal, !enabled);
}

bool modHazardsSupported(StKind kind) { return (kSupported & STAGE_BIT(kind)) != 0; }

bool modHazardsOn(StKind kind) { return !(*bits() & STAGE_BIT(kind)); }

void modHazardsSet(StKind kind, bool enabled)
{
	// the list stores every row when it closes
	if (modHazardsOn(kind) == (enabled != 0))
		return;

	modLogInfo("stage hazards set %s on stage %d", enabled ? "on" : "off", kind);
	store(STAGE_BIT(kind), !enabled);
}

bool modHazardsActive(StKind kind)
{
	const StageRow* row = modLoaderCurrent();
	bool on;

	if (row == NULL)
		on = modHazardsOn(kind);
	else if (row->flags & kStageHazards)
		on = modPrefsHazards(modLoaderIndex());
	else
		return false;

	return !modVersusApplies(gm_GetCurrentGameMode()) || (modHazardsEnabled() && on);
}

// ids past the stage bits have no hazard setting
void modHazardsReport(StKind kind)
{
	if (kind < kBits && !modHazardsActive(kind))
		modLogDebug("stage hazards off on base %d", kind);
}
