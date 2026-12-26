#include "stageprefs.h"

#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <mod/core/log.h>

#define kByteBits 8

// set bits turn a stage off so fresh saves keep every stage on
static bool enabled(const u8* off, s32 index) { return (off[index / kByteBits] & (1 << (index % kByteBits))) == 0; }

// the lists store every row when they close
static void set(const char* name, u8* off, s32 index, bool on)
{
	if (enabled(off, index) == (on != 0))
		return;

	modLogInfo("%s set %s on mod stage %d", name, on ? "on" : "off", index);

	if (on)
		off[index / kByteBits] &= ~(1 << (index % kByteBits));
	else
		off[index / kByteBits] |= 1 << (index % kByteBits);
}

static GmSaveData* saveData(void) { return &gmMainLib_GetCardData()->save_data; }

bool modStagePrefsInRandom(s32 index) { return enabled(saveData()->mod_stage_random_off, index); }

void modStagePrefsSetRandom(s32 index, bool on) { set("random stage", saveData()->mod_stage_random_off, index, on); }

bool modStagePrefsHazards(s32 index) { return enabled(saveData()->mod_stage_hazards_off, index); }

void modStagePrefsSetHazards(s32 index, bool on) { set("stage hazards", saveData()->mod_stage_hazards_off, index, on); }
