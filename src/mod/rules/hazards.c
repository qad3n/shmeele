#include "hazards.h"

#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/log.h>
#include <mod/core/vsrules.h>
#include <mod/stages/stageload.h>
#include <mod/stages/stageprefs.h>

#define STAGE_BIT(kind) (1U << (kind))

// set bits turn hazards off so fresh saves keep vanilla hazards
#define kGlobalBit (1U << 31)
#define kStageBits 31

static const u32 kSupported = STAGE_BIT(St_Kind_Izumi) | STAGE_BIT(St_Kind_PStadium) | STAGE_BIT(St_Kind_Castle) | STAGE_BIT(St_Kind_Kongo) | STAGE_BIT(St_Kind_Zebes) | STAGE_BIT(St_Kind_Corneria) | STAGE_BIT(St_Kind_Story) | STAGE_BIT(St_Kind_Onett) | STAGE_BIT(St_Kind_Garden) | STAGE_BIT(St_Kind_Kraid) | STAGE_BIT(St_Kind_Greens) | STAGE_BIT(St_Kind_Fourside) | STAGE_BIT(St_Kind_Inishie2) | STAGE_BIT(St_Kind_Venom) | STAGE_BIT(St_Kind_Flatzone) | STAGE_BIT(St_Kind_OldPupupu);

static u32* offBits(void) { return &gmMainLib_GetGamePrefs()->stage_hazards_off; }

static void setBit(u32 bit, bool set)
{
	if (set)
		*offBits() |= bit;
	else
		*offBits() &= ~bit;
}

bool modHazardsEnabled(void) { return (*offBits() & kGlobalBit) == 0; }

void modHazardsSetEnabled(bool enabled)
{
	modLogInfo("stage hazards set %s", enabled ? "on" : "off");
	setBit(kGlobalBit, !enabled);
}

bool modHazardsStageSupported(StKind kind) { return (kSupported & STAGE_BIT(kind)) != 0; }

bool modHazardsStageEnabled(StKind kind) { return (*offBits() & STAGE_BIT(kind)) == 0; }

void modHazardsSetStage(StKind kind, bool enabled)
{
	// the list stores every row when it closes
	if (modHazardsStageEnabled(kind) == (enabled != 0))
		return;

	modLogInfo("stage hazards set %s on stage %d", enabled ? "on" : "off", kind);
	setBit(STAGE_BIT(kind), !enabled);
}

bool modHazardsActive(StKind kind)
{
	const StageRow* row = modStageLoadCurrent();
	bool on;

	if (row == NULL)
		on = modHazardsStageEnabled(kind);
	else if ((row->flags & kStageHazards) != 0)
		on = modStagePrefsHazards(modStageLoadIndex());
	else
		return false;

	return !modVsRulesApplies(gm_GetCurrentGameMode()) || (modHazardsEnabled() && on);
}

// ids past the stage bits have no hazard setting
void modHazardsReport(StKind kind)
{
	if (kind < kStageBits && !modHazardsActive(kind))
		modLogDebug("stage hazards off on base %d", kind);
}
