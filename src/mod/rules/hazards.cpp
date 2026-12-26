#include "hazards.h"

#include <mod/core/log.h>
#include <mod/core/versus.h>
#include <mod/stages/loader.h>
#include <mod/stages/prefs.h>

extern "C"
{
#include <melee/gm/gm_1A3F.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
}

namespace hazards
{
	namespace
	{
#define STAGE_BIT(kind) (1U << (kind))

		// set bits turn hazards off
		const u32 kGlobal = 1U << 31;
		const s32 kBits = 31;

		const u32 kSupported = STAGE_BIT(St_Kind_Izumi) | STAGE_BIT(St_Kind_PStadium) | STAGE_BIT(St_Kind_Castle) | STAGE_BIT(St_Kind_Kongo) | STAGE_BIT(St_Kind_Zebes) | STAGE_BIT(St_Kind_Corneria) | STAGE_BIT(St_Kind_Story) | STAGE_BIT(St_Kind_Onett) | STAGE_BIT(St_Kind_Garden) | STAGE_BIT(St_Kind_Kraid) | STAGE_BIT(St_Kind_Greens) | STAGE_BIT(St_Kind_Fourside) | STAGE_BIT(St_Kind_Inishie2) | STAGE_BIT(St_Kind_Venom) | STAGE_BIT(St_Kind_Flatzone) | STAGE_BIT(St_Kind_OldPupupu);

		u32* bits() { return &gmMainLib_GetGamePrefs()->hazards_off; }

		void store(u32 bit, bool set)
		{
			if (set)
				*bits() |= bit;
			else
				*bits() &= ~bit;
		}
	}

	bool enabled() { return !(*bits() & kGlobal); }

	void enable(bool enabled)
	{
		log::info("stage hazards set %s", enabled ? "on" : "off");

		store(kGlobal, !enabled);
	}

	bool supported(StKind kind) { return (kSupported & STAGE_BIT(kind)) != 0; }

	bool on(StKind kind) { return !(*bits() & STAGE_BIT(kind)); }

	void set(StKind kind, bool enabled)
	{
		// the list stores every row when it closes
		if (on(kind) == (enabled != 0))
			return;

		log::info("stage hazards set %s on stage %d", enabled ? "on" : "off", kind);

		store(STAGE_BIT(kind), !enabled);
	}

	bool active(StKind kind)
	{
		const stages::Pack* row = loader::current();
		bool live;

		if (row == NULL)
			live = on(kind);
		else if (row->flags & stages::kHazards)
			live = prefs::hazards(loader::index());
		else
			return false;

		return !versus::applies(gm_GetCurrentGameMode()) || (enabled() && live);
	}

	// ids past the stage bits have no setting
	void report(StKind kind)
	{
		if (kind < kBits && !active(kind))
			log::debug("stage hazards off on base %d", kind);
	}
}
