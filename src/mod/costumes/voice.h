#ifndef MOD_COSTUMES_VOICE_H
#define MOD_COSTUMES_VOICE_H

extern "C"
{
#include <Runtime/platform.h>

#include <melee/ft/forward.h>
}

namespace voice
{
	bool known(u8 voice);
	u64 banks(u64 wanted, u32 (*sizes)[2], int room);
	int room(int room, const int* wanted, const int* states, u32 (*sizes)[2]);
	void load();
	s32 map(Fighter* fighter, s32 sfx);
	s32 mark(Fighter* fighter, s32 sfx);
	u16 sample(int* sfx);
}

#endif
