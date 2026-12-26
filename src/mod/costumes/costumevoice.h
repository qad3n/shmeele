#ifndef MOD_COSTUMES_COSTUMEVOICE_H
#define MOD_COSTUMES_COSTUMEVOICE_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

// free bit of HSD_SM flags, set while a sound plays the clip in x16
#define kCostumeVoiceFlag 0x200000

bool modCostumeVoiceKnown(u8 voice);
u64 modCostumeVoiceBanks(u64 wanted, u32 (*sizes)[2], int room);
int modCostumeVoiceRoom(int room, const int* wanted, const int* states, u32 (*sizes)[2]);
void modCostumeVoiceLoad(void);
s32 modCostumeVoiceMap(Fighter* fighter, s32 sfx);
s32 modCostumeVoiceMark(Fighter* fighter, s32 sfx);
u16 modCostumeVoiceSample(int* sfx);

#endif
