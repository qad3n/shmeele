#include "costumevoice.h"

#include "costumelist.h"
#include <dolphin/os.h>
#include <melee/ft/types.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/pl/player.h>

/* sound banks in the order of ssm_files in lbaudio_ax.c */
enum {
    BANK_SELECT = 3, /* the largest menu bank, one stays in during a match */
    BANK_DRMARIO = 9,
    BANK_LUIGI = 17,
    BANK_COUNT = 55
};

#define PLAYER_COUNT 4

/* sounds of the fighter's own bank and where the other voice starts */
typedef struct modCostumeVoice_Range {
    u8 first;
    u8 last;
    u8 to;
} modCostumeVoice_Range;

typedef struct modCostumeVoice_Pair {
    u8 own;
    u8 voice;
    u8 count;
    const modCostumeVoice_Range* ranges;
} modCostumeVoice_Pair;

/* only voices, both banks hold the same recordings of the shared moves and
 * the pill has no match in luigi's */
static const modCostumeVoice_Range modCostumeVoice_DrLuigi[] = {
    { 0, 0, 0 },     /* crowd chant */
    { 3, 3, 68 },    /* win pose */
    { 4, 4, 71 },    /* win pose */
    { 5, 5, 53 },    /* win pose */
    { 39, 101, 41 }, /* every voice line, same order in both */
};

static const modCostumeVoice_Pair modCostumeVoice_Pairs[] = {
    { BANK_DRMARIO, BANK_LUIGI, ARRAY_SIZE(modCostumeVoice_DrLuigi),
      modCostumeVoice_DrLuigi },
};

/* voice banks the running match has in sound memory */
static u64 modCostumeVoice_loaded;

static s32 modCostumeVoice_FirstSound(s32 bank)
{
    int first = 0;

    lbAudioAx_800230C8(bank, &first, NULL);
    return first;
}

static u64 modCostumeVoice_PlayerBank(s32 slot)
{
    s32 row;
    u8 voice;

    if (Player_GetPlayerSlotType(slot) == Gm_PKind_NA) {
        return 0;
    }
    row = modCostumeList_Find(Player_GetPlayerCharacter(slot), -1,
                              Player_GetCostumeId(slot));
    if (row < 0) {
        return 0;
    }
    voice = modCostumeList_Get(row)->voice;
    return voice == 0 ? 0 : 1ULL << voice;
}

static u32 modCostumeVoice_Size(u64 banks, u32 (*sizes)[2])
{
    u32 size = 0;
    s32 i;

    for (i = 0; i < BANK_COUNT; i++) {
        if (banks & (1ULL << i)) {
            size += sizes[i][0];
        }
    }
    return size;
}

/* called with the banks a match is about to load, the game asserts when they
 * outgrow sound memory so a voice that does not fit is left out */
u64 modCostumeVoice_Banks(u64 wanted, u32 (*sizes)[2], int room)
{
    u64 voices = 0;
    s32 i;

    modCostumeVoice_loaded = 0;
    for (i = 0; i < PLAYER_COUNT; i++) {
        voices |= modCostumeVoice_PlayerBank(i);
    }
    if (voices == 0) {
        return 0;
    }
    if (modCostumeVoice_Size(wanted | voices, sizes) + sizes[BANK_SELECT][0] >
        room)
    {
        OSReport("mod: costume voice left out, sound memory is full\n");
        return 0;
    }
    modCostumeVoice_loaded = voices;
    OSReport("mod: costume voice loaded\n");
    return voices;
}

/* a costume with another fighter's voice plays that fighter's line wherever
 * its own bank has one, every other sound stays its own */
s32 modCostumeVoice_Map(Fighter* fp, s32 sfx)
{
    const modCostumeVoice_Pair* pair;
    s32 own;
    s32 sound;
    u8 voice;
    u32 i;
    s32 k;

    if (modCostumeVoice_loaded == 0) {
        return sfx;
    }
    voice = modCostumeList_Voice(fp->kind, fp->costume_id);
    if (voice == 0 || !(modCostumeVoice_loaded & (1ULL << voice))) {
        return sfx;
    }
    own = lbAudioAx_80023130(sfx);
    for (i = 0; i < ARRAY_SIZE(modCostumeVoice_Pairs); i++) {
        pair = &modCostumeVoice_Pairs[i];
        if (pair->own != own || pair->voice != voice) {
            continue;
        }
        sound = sfx - modCostumeVoice_FirstSound(own);
        for (k = 0; k < pair->count; k++) {
            const modCostumeVoice_Range* range = &pair->ranges[k];

            if (sound >= range->first && sound <= range->last) {
                return modCostumeVoice_FirstSound(voice) + range->to + sound -
                       range->first;
            }
        }
    }
    return sfx;
}
