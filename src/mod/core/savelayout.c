#include <Runtime/platform.h>

#include <stddef.h>

#include <melee/gm/types.h>

/* the mod build turns the game's own ASSERT_SIZE checks off, and the save
 * bits the mod uses are only padding while every vanilla field keeps its
 * offset, so a field that moves stops the build here */
STATIC_ASSERT(sizeof(struct GamePrefs) == 0x20);
STATIC_ASSERT(offsetof(struct GamePrefs, stage_first) == 0x1);
STATIC_ASSERT(offsetof(struct GamePrefs, hitbox_display) == 0x2);
STATIC_ASSERT(offsetof(struct GamePrefs, debug_display) == 0x3);
STATIC_ASSERT(offsetof(struct GamePrefs, stage_hazards_off) == 0x4);
STATIC_ASSERT(offsetof(struct GamePrefs, item_mask) == 0x8);
STATIC_ASSERT(offsetof(struct GamePrefs, rumble_enabled) == 0x10);
STATIC_ASSERT(offsetof(struct GamePrefs, sound_balance) == 0x14);
STATIC_ASSERT(offsetof(struct GamePrefs, deflicker) == 0x15);
STATIC_ASSERT(offsetof(struct GamePrefs, saved_language) == 0x16);
STATIC_ASSERT(offsetof(struct GamePrefs, input_display) == 0x17);
STATIC_ASSERT(offsetof(struct GamePrefs, stage_mask) == 0x18);

STATIC_ASSERT(sizeof(GmSaveData) == 0x1790);
STATIC_ASSERT(offsetof(GmSaveData, trophy_flags) == 0x46C);
STATIC_ASSERT(offsetof(GmSaveData, mod_stage_random_off) == 0x6B6);
STATIC_ASSERT(offsetof(GmSaveData, mod_stage_hazards_off) == 0x6BC);
STATIC_ASSERT(offsetof(GmSaveData, x1F2C) == 0x6C4);
