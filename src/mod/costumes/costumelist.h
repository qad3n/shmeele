#ifndef MOD_COSTUMES_COSTUMELIST_H
#define MOD_COSTUMES_COSTUMELIST_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>

// mirrors FILE_SIZE in tools/costumepack.py
#define kCostumeFileSize 16

// written by tools/costumepack.py so both sides share this layout
typedef struct CostumeRow
{
	/* +0 */ u8 ckind;
	/* +1 */ u8 kind;

	// vanilla costume whose shape the recolor keeps
	/* +2 */ u8 base;
	/* +3 */ u8 slot;
	/* +4 */ char file[kCostumeFileSize];

	// game and watch costumes differ only by these
	/* +14 */ GXColor tint;
	/* +18 */ GXColor outline;

	// sound bank of another fighter or zero
	/* +1C */ u8 voice;
	/* +1D */ u8 pad[3];
} CostumeRow;

void modCostumeListBoot(void);
void modCostumeListSync(u8 mode);
s32 modCostumeListEntry(const char* file);
s32 modCostumeListFind(u8 ckind, s32 kind, u8 slot);
s32 modCostumeListPartner(s32 index);
const CostumeRow* modCostumeListRow(s32 index);
s32 modCostumeListSlots(void);
u8 modCostumeListColors(u8 ckind);
u32 modCostumeListBase(FighterKind kind, u32 costume);
GXColor* modCostumeListTint(FighterKind kind, u32 costume, GXColor* vanilla);
GXColor* modCostumeListOutline(FighterKind kind, u32 costume, GXColor* vanilla);
u8 modCostumeListVoice(FighterKind kind, u32 costume);
HSD_Joint* modCostumeListHat(FighterKind kind, u32 costume, char** symbols, HSD_Joint** cache);
s32 modCostumeListIcon(CharacterKind ckind, s32 kind, s32 costume);

#endif
