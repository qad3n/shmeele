extern "C"
{
#include <Runtime/platform.h>

#include <stddef.h>

#include <melee/gm/types.h>
}

// ASSERT_SIZE is off in the mod build
STATIC_ASSERT(sizeof(struct GamePrefs) == 0x20);
STATIC_ASSERT(offsetof(struct GamePrefs, order) == 0x1);
STATIC_ASSERT(offsetof(struct GamePrefs, hitbox) == 0x2);
STATIC_ASSERT(offsetof(struct GamePrefs, debug) == 0x3);
STATIC_ASSERT(offsetof(struct GamePrefs, hazards_off) == 0x4);
STATIC_ASSERT(offsetof(struct GamePrefs, item_mask) == 0x8);
STATIC_ASSERT(offsetof(struct GamePrefs, rumble_enabled) == 0x10);
STATIC_ASSERT(offsetof(struct GamePrefs, sound_balance) == 0x14);
STATIC_ASSERT(offsetof(struct GamePrefs, deflicker) == 0x15);
STATIC_ASSERT(offsetof(struct GamePrefs, saved_language) == 0x16);
STATIC_ASSERT(offsetof(struct GamePrefs, inputs) == 0x17);
STATIC_ASSERT(offsetof(struct GamePrefs, stage_mask) == 0x18);

STATIC_ASSERT(sizeof(GmSaveData) == 0x1790);
STATIC_ASSERT(offsetof(GmSaveData, trophy_flags) == 0x46C);
STATIC_ASSERT(offsetof(GmSaveData, random_off) == 0x6B6);
STATIC_ASSERT(offsetof(GmSaveData, hazards_off) == 0x6BC);
STATIC_ASSERT(offsetof(GmSaveData, x1F2C) == 0x6C4);
