#ifndef MOD_HOOKS_VOICE_H
#define MOD_HOOKS_VOICE_H

// free HSD_SM flag bit for clips in x16
#define kVoiceFlag 0x200000

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

	u64 voice_banks(u64 wanted, u32 (*sizes)[2], int room);
	int voice_room(int room, const int* wanted, const int* states, u32 (*sizes)[2]);
	void voice_load(void);
	s32 voice_map(Fighter* fighter, s32 sfx);
	s32 voice_mark(Fighter* fighter, s32 sfx);
	u16 voice_sample(int* sfx);

#ifdef __cplusplus
}
#endif

#endif
