#include "prefs.h"

#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/log.h>

#define kBits 8

// set bits turn a stage off so fresh saves keep every stage on
static bool enabled(const u8* off, s32 index) { return (off[index / kBits] & (1 << (index % kBits))) == 0; }

// the lists store every row when they close
static void set(const char* name, u8* off, s32 index, bool on)
{
	if (enabled(off, index) == (on != 0))
		return;

	modLogInfo("%s set %s on mod stage %d", name, on ? "on" : "off", index);

	if (on)
		off[index / kBits] &= ~(1 << (index % kBits));
	else
		off[index / kBits] |= 1 << (index % kBits);
}

static GmSaveData* data(void) { return &gmMainLib_GetCardData()->save_data; }

bool modPrefsRandom(s32 index) { return enabled(data()->mod_stage_random_off, index); }

void modPrefsSetRandom(s32 index, bool on) { set("random stage", data()->mod_stage_random_off, index, on); }

bool modPrefsHazards(s32 index) { return enabled(data()->mod_stage_hazards_off, index); }

void modPrefsSetHazards(s32 index, bool on) { set("stage hazards", data()->mod_stage_hazards_off, index, on); }
