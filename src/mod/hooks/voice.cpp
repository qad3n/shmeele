#include "voice.h"

#include <mod/costumes/voice.h>

extern "C"
{
	u64 voice_banks(u64 wanted, u32 (*sizes)[2], int room) { return voice::banks(wanted, sizes, room); }
	int voice_room(int room, const int* wanted, const int* states, u32 (*sizes)[2]) { return voice::room(room, wanted, states, sizes); }
	void voice_load() { voice::load(); }
	s32 voice_map(Fighter* fighter, s32 sfx) { return voice::map(fighter, sfx); }
	s32 voice_mark(Fighter* fighter, s32 sfx) { return voice::mark(fighter, sfx); }
	u16 voice_sample(int* sfx) { return voice::sample(sfx); }
}
