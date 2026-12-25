#ifndef MOD_COSTUMEVOICE_H
#define MOD_COSTUMEVOICE_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>

u64 modCostumeVoice_Banks(u64 wanted, u32 (*sizes)[2], int room);
s32 modCostumeVoice_Map(Fighter* fp, s32 sfx);

#endif
