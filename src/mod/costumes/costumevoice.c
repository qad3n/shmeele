#include "costumevoice.h"

#include "costumelist.h"
#include <dolphin/dvd.h>
#include <melee/ft/types.h>
#include <melee/lb/lb_0195.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbfile.h>
#include <melee/pl/player.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/synth.h>

// in the order of ssm_files in lbaudio_ax.c
typedef enum Bank
{
	// the largest menu bank and one stays in during a match
	BankSelect = 3,
	BankDrMario = 9,
	BankFox = 11,
	BankLuigi = 17,
	BankCount = 55,

	// clips in a file of the mod
	BankWolf = BankCount,
	BankEnd,
} Bank;

#define kPlayers 4

// the group of sound memory that holds the fighter and stage banks
#define kSynthGroup 2

// banks that stay in sound memory all session
#define kResident 0x48000000000003ULL

// a sound id is the bank times this plus the sound
#define kBankSounds 10000

// ids past every vanilla sound of a bank name the same sound with a clip
#define kClipSounds 5000

// past every sample id in smash2.sem, mirrors VoiceFile in tools/costumepack.py
#define kClipFirst 0x1000

typedef struct Range
{
	u8 first;
	u8 last;
	u8 to;
} Range;

typedef struct Pair
{
	u8 own;
	u8 voice;
	u8 count;
	const Range* ranges;

	// the ranges then lead to clips in this file
	const char* file;
} Pair;

// both banks hold the same move sounds so only voices are mapped
static const Range kDrLuigi[] = {
	{ 3, 3, 68 },
	{ 4, 4, 71 },
	{ 5, 5, 53 },
	{ 39, 101, 41 },
};

// clips by the moment the ace build plays them at and not by their place in its bank
static const Range kWolf[] = {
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

static const Pair kPairs[] = {
	{ BankDrMario, BankLuigi, ARRAY_SIZE(kDrLuigi), kDrLuigi, NULL },
	{ BankFox, BankWolf, ARRAY_SIZE(kWolf), kWolf, "/audio/mdwolf.ssm" },
};

static u64 g_loaded;

// disc entry of each clip file in sound memory or zero
static s32 g_entries[ARRAY_SIZE(kPairs)];
static bool g_starting;

static s32 firstSound(s32 bank)
{
	int first = 0;

	lbAudioAx_800230C8(bank, &first, NULL);
	return first;
}

static bool loaded(u8 voice) { return (g_loaded & (1ULL << voice)) != 0; }

static const Range* findRange(const Pair* pair, s32 sound)
{
	s32 i;

	for (i = 0; i < pair->count; i++)
	{
		const Range* range = &pair->ranges[i];

		if (sound >= range->first && sound <= range->last)
			return range;
	}

	return NULL;
}

static u64 playerBank(s32 slot)
{
	s32 row;
	u8 voice;

	if (Player_GetPlayerSlotType(slot) == Gm_PKind_NA)
		return 0;

	row = modCostumeListFind(Player_GetPlayerCharacter(slot), -1, Player_GetCostumeId(slot));
	if (row < 0)
		return 0;

	voice = modCostumeListRow(row)->voice;
	return voice == 0 ? 0 : 1ULL << voice;
}

static s32 measure(u64 banks, u32 (*sizes)[2])
{
	s32 size = 0;
	s32 i;

	for (i = 0; i < BankCount; i++)
	{
		if ((banks & (1ULL << i)) != 0)
			size += sizes[i][0];
	}

	return size;
}

static s32 measureClips(u64 voices)
{
	s32 size = 0;
	u32 i;

	for (i = 0; i < ARRAY_SIZE(kPairs); i++)
	{
		if (kPairs[i].file != NULL && (voices & (1ULL << kPairs[i].voice)) != 0)
			size += lbFile_8001634C(DVDConvertPathToEntrynum(kPairs[i].file));
	}

	return size;
}

static u64 missingClips(u64 voices)
{
	u64 missing = 0;
	u32 i;

	for (i = 0; i < ARRAY_SIZE(kPairs); i++)
	{
		const Pair* pair = &kPairs[i];

		if (pair->file == NULL || (voices & (1ULL << pair->voice)) == 0 || DVDConvertPathToEntrynum(pair->file) != -1)
			continue;

		modLogWarn("%s is not on the disc", pair->file);
		missing |= 1ULL << pair->voice;
	}

	return missing;
}

static void drop(u32 index)
{
	HSD_SynthSFXGroupDataRemove(g_entries[index]);
	HSD_SynthSFXBankDeflag(kSynthGroup);
	HSD_SynthSFXBankDeflagSync();
	g_entries[index] = 0;
}

bool modCostumeVoiceKnown(u8 voice) { return voice < BankEnd; }

// the game asserts when the banks outgrow sound memory so a voice that does not fit is left out
u64 modCostumeVoiceBanks(u64 wanted, u32 (*sizes)[2], int room)
{
	u64 voices = 0;
	s32 i;

	g_loaded = 0;
	g_starting = true;

	for (i = 0; i < kPlayers; i++)
		voices |= playerBank(i);

	voices &= ~missingClips(voices);
	if (voices == 0)
		return 0;

	if (measure(wanted | voices, sizes) + measureClips(voices) + (s32)sizes[BankSelect][0] > room)
	{
		modLogWarn("costume voice left out, sound memory is full");
		return 0;
	}

	g_loaded = voices;
	modLogInfo("costume voice loaded");
	return voices & ((1ULL << BankCount) - 1);
}

// clips stay for the results screen and leave as soon as the game wants their room
int modCostumeVoiceRoom(int room, const int* wanted, const int* states, u32 (*sizes)[2])
{
	u64 banks = 0;
	int left;
	u32 i;

	for (i = 0; i < BankCount; i++)
	{
		if (wanted[i] != -1)
			banks |= 1ULL << i;
	}

	left = room - measure(banks & ~kResident, sizes);

	for (i = 0; i < ARRAY_SIZE(kPairs); i++)
	{
		const Pair* pair = &kPairs[i];
		int size;

		if (pair->file == NULL)
			continue;

		if (!g_starting && loaded(pair->voice) && (wanted[pair->own] == -1 || states[pair->own] == -1 || measureClips(1ULL << pair->voice) > left))
			g_loaded &= ~(1ULL << pair->voice);

		if (g_entries[i] != 0 && (g_starting || !loaded(pair->voice)))
			drop(i);

		if (!loaded(pair->voice))
			continue;

		size = measureClips(1ULL << pair->voice);
		left -= size;
		room -= size;
	}

	return room;
}

void modCostumeVoiceLoad(void)
{
	u32 i;

	for (i = 0; i < ARRAY_SIZE(kPairs); i++)
	{
		if (kPairs[i].file != NULL && loaded(kPairs[i].voice))
			g_entries[i] = HSD_SynthSFXLoad(kPairs[i].file, kSynthGroup, NULL, 0);
	}

	HSD_SynthSFXWaitForLoadCompletion(lb_800195D0);
	g_starting = false;
}

static const Pair* findPair(const Fighter* fighter, s32 sfx)
{
	s32 own;
	u8 voice;
	u32 i;

	if (g_loaded == 0)
		return NULL;

	voice = modCostumeListVoice(fighter->kind, fighter->costume_id);
	if (voice == 0 || !loaded(voice))
		return NULL;

	own = lbAudioAx_80023130(sfx);

	for (i = 0; i < ARRAY_SIZE(kPairs); i++)
	{
		if (kPairs[i].own == own && kPairs[i].voice == voice)
			return &kPairs[i];
	}

	return NULL;
}

s32 modCostumeVoiceMap(Fighter* fighter, s32 sfx)
{
	const Pair* pair = findPair(fighter, sfx);
	const Range* range;
	s32 sound;

	if (pair == NULL || pair->file != NULL)
		return sfx;

	sound = sfx - firstSound(pair->own);
	range = findRange(pair, sound);
	return range == NULL ? sfx : firstSound(pair->voice) + range->to + sound - range->first;
}

// runs after the game picked the pitch for the fighter's size
s32 modCostumeVoiceMark(Fighter* fighter, s32 sfx)
{
	const Pair* pair = findPair(fighter, sfx);

	if (pair == NULL || pair->file == NULL || findRange(pair, sfx - firstSound(pair->own)) == NULL)
		return sfx;

	return sfx + kClipSounds;
}

// gives the game its own sound back and the sample to play in it or zero
u16 modCostumeVoiceSample(int* sfx)
{
	s32 sound = *sfx % kBankSounds - kClipSounds;
	u32 i;

	if (sound < 0)
		return 0;

	for (i = 0; i < ARRAY_SIZE(kPairs); i++)
	{
		const Pair* pair = &kPairs[i];
		const Range* range;

		if (pair->file == NULL || pair->own != *sfx / kBankSounds)
			continue;

		*sfx -= kClipSounds;
		range = findRange(pair, sound);
		return range == NULL || !loaded(pair->voice) ? 0 : kClipFirst + range->to;
	}

	return 0;
}
