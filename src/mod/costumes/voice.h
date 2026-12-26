#ifndef MOD_COSTUMES_VOICE_H
#define MOD_COSTUMES_VOICE_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

// free bit of HSD_SM flags, set while a sound plays the clip in x16
#define kVoiceFlag 0x200000

bool modVoiceKnown(u8 voice);
u64 modVoiceBanks(u64 wanted, u32 (*sizes)[2], int room);
int modVoiceRoom(int room, const int* wanted, const int* states, u32 (*sizes)[2]);
void modVoiceLoad(void);
s32 modVoiceMap(Fighter* fighter, s32 sfx);
s32 modVoiceMark(Fighter* fighter, s32 sfx);
u16 modVoiceSample(int* sfx);

#endif
