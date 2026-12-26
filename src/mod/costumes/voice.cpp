#include "voice.h"

#include "costume.h"
#include <mod/core/log.h>

extern "C"
{
#include <dolphin/dvd.h>
#include <melee/ft/types.h>
#include <melee/lb/lb_0195.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbfile.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/synth.h>
}

namespace voice
{
	namespace
	{
		// order of ssm_files in lbaudio_ax.c
		enum Bank
		{
			// largest menu bank
			BankSelect = 3,
			BankDrMario = 9,
			BankFox = 11,
			BankKoopa = 15,
			BankLuigi = 17,
			BankMars = 19,
			BankMewtwo = 20,
			BankNess = 21,
			BankPeach = 22,
			BankPikachu = 24,
			BankCount = 55,

			// mirrors VOICES in tools/costumepack.py
			BankWolf = BankCount,
			BankLucina,
			BankDaisy,
			BankLucas,
			BankShadow,
			BankBlastoise,
			BankRaichu,
			BankEnd,
		};

		const s32 kPlayers = 4;

		// sound memory group of fighter and stage banks
		const s32 kGroup = 2;

		// banks that stay loaded all session
		const u64 kResident = 0x48000000000003ULL;

		// sound id is bank times this plus sound
		const s32 kStride = 10000;

		// clip ids sit past every vanilla sound
		const s32 kClips = 5000;

		// mirrors VoiceFile in tools/costumepack.py
		const s32 kFirst = 0x1000;

		// sample ids per clip file
		const s32 kSpan = 0x40;

		struct Range
		{
			u8 first;
			u8 last;
			u8 to;
		};

		struct Pair
		{
			u8 own;
			u8 voice;
			u8 count;
			const Range* ranges;

			// ranges lead to clips in this file
			const char* file;
		};

		// move sounds are the same in both banks
		const Range kDrLuigi[] =
		{
			{ 3, 3, 68 },
			{ 4, 4, 71 },
			{ 5, 5, 53 },
			{ 39, 101, 41 },
		};

		// matched by the moment ace plays them
		const Range kWolf[] =
		{
			{ 0, 0, 0 },
			{ 10, 12, 18 },
			{ 13, 15, 19 },
			{ 16, 18, 1 },
			{ 19, 24, 2 },
			{ 25, 27, 3 },
			{ 28, 30, 4 },
			{ 31, 33, 5 },
			{ 34, 36, 6 },
			{ 37, 39, 12 },
			{ 40, 42, 8 },
			{ 43, 45, 9 },
			{ 46, 48, 10 },
			{ 49, 51, 11 },
			{ 55, 57, 7 },
			{ 58, 60, 5 },
			{ 61, 63, 12 },
			{ 64, 66, 13 },
			{ 67, 69, 14 },
			{ 70, 72, 15 },
			{ 73, 75, 16 },
			{ 76, 78, 17 },
		};

		const Range kLucina[] =
		{
			{ 0, 0, 0 },
			{ 7, 9, 1 },
			{ 10, 12, 3 },
			{ 13, 15, 2 },
			{ 16, 18, 3 },
			{ 19, 21, 4 },
			{ 22, 24, 5 },
			{ 25, 27, 6 },
			{ 28, 30, 7 },
			{ 31, 33, 1 },
			{ 34, 36, 8 },
			{ 37, 45, 9 },
			{ 46, 48, 4 },
			{ 49, 51, 10 },
			{ 52, 54, 11 },
			{ 55, 57, 12 },
			{ 58, 60, 13 },
			{ 61, 63, 14 },
			{ 64, 66, 15 },
			{ 67, 69, 16 },
			{ 70, 72, 17 },
			{ 76, 78, 18 },
			{ 79, 81, 19 },
			{ 82, 84, 20 },
			{ 85, 87, 21 },
			{ 88, 90, 22 },
			{ 91, 93, 23 },
			{ 94, 96, 24 },
		};

		const Range kDaisy[] =
		{
			{ 0, 0, 0 },
			{ 1, 3, 1 },
			{ 4, 6, 2 },
			{ 7, 9, 3 },
			{ 10, 12, 4 },
			{ 13, 15, 5 },
			{ 16, 18, 6 },
			{ 19, 21, 7 },
			{ 22, 24, 8 },
			{ 25, 27, 9 },
			{ 28, 30, 10 },
			{ 37, 39, 11 },
			{ 43, 45, 12 },
			{ 46, 48, 13 },
			{ 49, 51, 14 },
			{ 52, 54, 15 },
			{ 55, 57, 1 },
			{ 58, 60, 8 },
		};

		const Range kLucas[] =
		{
			{ 0, 0, 0 },
			{ 5, 5, 5 },
			{ 6, 8, 1 },
			{ 9, 11, 2 },
			{ 12, 14, 3 },
			{ 15, 17, 4 },
			{ 18, 20, 5 },
			{ 21, 23, 6 },
			{ 24, 26, 7 },
			{ 27, 29, 8 },
			{ 30, 32, 9 },
			{ 33, 35, 10 },
			{ 36, 38, 11 },
			{ 39, 41, 12 },
			{ 42, 44, 5 },
			{ 45, 47, 13 },
			{ 48, 50, 14 },
			{ 51, 53, 15 },
			{ 54, 56, 18 },
			{ 57, 59, 16 },
			{ 60, 62, 17 },
			{ 63, 65, 18 },
		};

		const Range kShadow[] =
		{
			{ 1, 6, 0 },
			{ 7, 9, 1 },
			{ 10, 12, 2 },
			{ 13, 15, 3 },
			{ 16, 18, 4 },
			{ 19, 21, 5 },
			{ 22, 24, 6 },
			{ 25, 27, 7 },
			{ 28, 30, 8 },
			{ 31, 33, 9 },
			{ 34, 36, 10 },
			{ 37, 39, 11 },
			{ 40, 42, 13 },
			{ 43, 45, 12 },
			{ 46, 48, 14 },
			{ 49, 51, 0 },
			{ 52, 54, 15 },
			{ 55, 57, 0 },
			{ 58, 63, 16 },
			{ 64, 66, 17 },
			{ 67, 69, 1 },
			{ 70, 72, 13 },
			{ 73, 75, 18 },
		};

		const Range kBlastoise[] =
		{
			{ 0, 0, 0 },
			{ 5, 5, 1 },
			{ 6, 6, 2 },
			{ 7, 7, 3 },
			{ 8, 10, 4 },
			{ 11, 13, 2 },
			{ 14, 16, 5 },
			{ 17, 19, 3 },
			{ 20, 22, 1 },
			{ 23, 25, 6 },
			{ 29, 31, 7 },
			{ 32, 34, 8 },
			{ 35, 37, 9 },
			{ 38, 40, 10 },
			{ 41, 43, 11 },
			{ 44, 46, 8 },
		};

		const Range kRaichu[] =
		{
			{ 0, 0, 0 },
			{ 4, 4, 1 },
			{ 6, 6, 2 },
			{ 7, 9, 1 },
			{ 10, 12, 3 },
			{ 13, 15, 4 },
			{ 16, 18, 5 },
			{ 19, 21, 6 },
			{ 22, 24, 7 },
			{ 25, 27, 8 },
			{ 28, 30, 9 },
			{ 31, 33, 10 },
			{ 34, 36, 11 },
			{ 37, 39, 12 },
			{ 40, 42, 13 },
			{ 43, 45, 14 },
			{ 46, 48, 15 },
			{ 49, 51, 16 },
			{ 52, 54, 17 },
			{ 55, 57, 2 },
			{ 58, 60, 18 },
			{ 61, 63, 19 },
			{ 64, 66, 20 },
			{ 67, 69, 21 },
			{ 73, 75, 22 },
		};

		const Pair kPairs[] =
		{
			{ BankDrMario, BankLuigi, ARRAY_SIZE(kDrLuigi), kDrLuigi, NULL },
			{ BankFox, BankWolf, ARRAY_SIZE(kWolf), kWolf, "/audio/mdwolf.ssm" },
			{ BankMars, BankLucina, ARRAY_SIZE(kLucina), kLucina, "/audio/mdlucina.ssm" },
			{ BankPeach, BankDaisy, ARRAY_SIZE(kDaisy), kDaisy, "/audio/mddaisy.ssm" },
			{ BankNess, BankLucas, ARRAY_SIZE(kLucas), kLucas, "/audio/mdlucas.ssm" },
			{ BankMewtwo, BankShadow, ARRAY_SIZE(kShadow), kShadow, "/audio/mdshadow.ssm" },
			{ BankKoopa, BankBlastoise, ARRAY_SIZE(kBlastoise), kBlastoise, "/audio/mdblastoise.ssm" },
			{ BankPikachu, BankRaichu, ARRAY_SIZE(kRaichu), kRaichu, "/audio/mdraichu.ssm" },
		};

		u64 g_loaded;

		// disc entry per loaded clip file or zero
		s32 g_entries[ARRAY_SIZE(kPairs)];
		bool g_starting;

		s32 base(s32 bank)
		{
			int first = 0;

			lbAudioAx_800230C8(bank, &first, NULL);
			return first;
		}

		bool loaded(u8 voice) { return (g_loaded & (1ULL << voice)) != 0; }

		const Range* match(const Pair& pair, s32 sound)
		{
			for (s32 i = 0; i < pair.count; i++)
			{
				const Range* range = &pair.ranges[i];

				if (sound >= range->first && sound <= range->last)
					return range;
			}

			return NULL;
		}

		u64 pick(s32 slot)
		{
			u8 voice;

			if (Player_GetPlayerSlotType(slot) == Gm_PKind_NA)
				return 0;

			s32 row = costume::find(Player_GetPlayerCharacter(slot), -1, Player_GetCostumeId(slot));
			if (row < 0)
				return 0;

			voice = costume::row(row)->voice;
			return voice == 0 ? 0 : 1ULL << voice;
		}

		s32 measure(u64 banks, u32 (*sizes)[2])
		{
			s32 size = 0;

			for (s32 i = 0; i < BankCount; i++)
			{
				if ((banks & (1ULL << i)) != 0)
					size += sizes[i][0];
			}

			return size;
		}

		s32 total(u64 voices)
		{
			s32 size = 0;

			for (u32 i = 0; i < ARRAY_SIZE(kPairs); i++)
			{
				if (kPairs[i].file != NULL && (voices & (1ULL << kPairs[i].voice)) != 0)
					size += lbFile_8001634C(DVDConvertPathToEntrynum(kPairs[i].file));
			}

			return size;
		}

		u64 absent(u64 voices)
		{
			u64 missing = 0;

			for (u32 i = 0; i < ARRAY_SIZE(kPairs); i++)
			{
				const Pair* pair = &kPairs[i];

				if (pair->file == NULL || (voices & (1ULL << pair->voice)) == 0 || DVDConvertPathToEntrynum(pair->file) != -1)
					continue;

				log::warn("%s is not on the disc", pair->file);

				missing |= 1ULL << pair->voice;
			}

			return missing;
		}

		void drop(u32 index)
		{
			HSD_SynthSFXGroupDataRemove(g_entries[index]);
			HSD_SynthSFXBankDeflag(kGroup);
			HSD_SynthSFXBankDeflagSync();

			g_entries[index] = 0;
		}
	}

	bool known(u8 voice) { return voice < BankEnd; }

	// a voice that does not fit is dropped
	u64 banks(u64 wanted, u32 (*sizes)[2], int room)
	{
		u64 left = 0;

		g_loaded = 0;
		g_starting = true;
		room -= sizes[BankSelect][0];

		for (s32 i = 0; i < kPlayers; i++)
		{
			u64 voice = pick(i);
			u64 voices = g_loaded | voice;

			if (voices == g_loaded || (left & voice) != 0)
				continue;

			if (absent(voice) == 0 && measure(wanted | voices, sizes) + total(voices) <= room)
			{
				g_loaded = voices;

				log::info("costume voice loaded for P%d", i + 1);
				continue;
			}

			left |= voice;

			log::warn("costume voice left out for P%d", i + 1);
		}

		return g_loaded & ((1ULL << BankCount) - 1);
	}

	// clips stay for the results screen
	int room(int room, const int* wanted, const int* states, u32 (*sizes)[2])
	{
		u64 banks = 0;

		for (u32 i = 0; i < BankCount; i++)
		{
			if (wanted[i] != -1)
				banks |= 1ULL << i;
		}

		int left = room - measure(banks & ~kResident, sizes);

		for (u32 i = 0; i < ARRAY_SIZE(kPairs); i++)
		{
			const Pair* pair = &kPairs[i];

			if (pair->file == NULL)
				continue;

			if (!g_starting && loaded(pair->voice) && (wanted[pair->own] == -1 || states[pair->own] == -1 || total(1ULL << pair->voice) > left))
				g_loaded &= ~(1ULL << pair->voice);

			if (g_entries[i] != 0 && (g_starting || !loaded(pair->voice)))
				drop(i);

			if (!loaded(pair->voice))
				continue;

			int size = total(1ULL << pair->voice);
			left -= size;
			room -= size;
		}

		return room;
	}

	void load()
	{
		for (u32 i = 0; i < ARRAY_SIZE(kPairs); i++)
		{
			if (kPairs[i].file != NULL && loaded(kPairs[i].voice))
				g_entries[i] = HSD_SynthSFXLoad(kPairs[i].file, kGroup, NULL, 0);
		}

		HSD_SynthSFXWaitForLoadCompletion(lb_800195D0);

		g_starting = false;
	}

	namespace
	{
		const Pair* find(const Fighter* fighter, s32 sfx)
		{
			if (g_loaded == 0)
				return NULL;

			u8 voice = costume::voice(fighter->kind, fighter->costume_id);
			if (voice == 0 || !loaded(voice))
				return NULL;

			s32 own = lbAudioAx_80023130(sfx);

			for (u32 i = 0; i < ARRAY_SIZE(kPairs); i++)
			{
				if (kPairs[i].own == own && kPairs[i].voice == voice)
					return &kPairs[i];
			}

			return NULL;
		}
	}

	s32 map(Fighter* fighter, s32 sfx)
	{
		const Pair* pair = find(fighter, sfx);
		const Range* range;

		if (pair == NULL || pair->file != NULL)
			return sfx;

		s32 sound = sfx - base(pair->own);
		range = match(*pair, sound);
		return range == NULL ? sfx : base(pair->voice) + range->to + sound - range->first;
	}

	// runs after the size pitch is picked
	s32 mark(Fighter* fighter, s32 sfx)
	{
		const Pair* pair = find(fighter, sfx);

		if (pair == NULL || pair->file == NULL || match(*pair, sfx - base(pair->own)) == NULL)
			return sfx;

		return sfx + kClips;
	}

	// restores sfx and returns its sample or zero
	u16 sample(int* sfx)
	{
		s32 sound = *sfx % kStride - kClips;

		if (sound < 0)
			return 0;

		for (u32 i = 0; i < ARRAY_SIZE(kPairs); i++)
		{
			const Pair* pair = &kPairs[i];
			const Range* range;

			if (pair->file == NULL || pair->own != *sfx / kStride)
				continue;

			*sfx -= kClips;
			range = match(*pair, sound);
			return range == NULL || !loaded(pair->voice) ? 0 : kFirst + (pair->voice - BankCount) * kSpan + range->to;
		}

		return 0;
	}
}
