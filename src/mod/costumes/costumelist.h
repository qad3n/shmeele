#ifndef MOD_COSTUMELIST_H
#define MOD_COSTUMELIST_H

#include <Runtime/platform.h>

#include <melee/ft/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>

/* mirrors COSTUME_MAX and FILE_SIZE in tools/costumepack.py */
#define MOD_COSTUME_MAX 96
#define MOD_COSTUME_FILE_SIZE 16

/* written by tools/costumepack.py so both sides share this layout */
typedef struct modCostumeList_Row {
    /* +0 */ u8 ckind; /* select icon, zelda for sheik too */
    /* +1 */ u8 kind;  /* FighterKind */
    /* +2 */ u8 base;  /* vanilla costume the recolor keeps the shape of */
    /* +3 */ u8 slot;  /* costume id, past the vanilla ones */
    /* +4 */ char file[MOD_COSTUME_FILE_SIZE];
    /* +14 */ GXColor tint;    /* game and watch costumes differ only by it */
    /* +18 */ GXColor outline; /* and his outline, vanilla shares one */
    /* +1C */ u8 voice; /* sound bank of another fighter's voice, or zero */
    /* +1D */ u8 pad[3];
} modCostumeList_Row;

void modCostumeList_Load(void);
void modCostumeList_Sync(u8 mode);
s32 modCostumeList_Entry(const char* file);
s32 modCostumeList_Find(u8 ckind, s32 kind, u8 slot);
const modCostumeList_Row* modCostumeList_Get(s32 index);
s32 modCostumeList_Slots(void);
u8 modCostumeList_Colors(u8 ckind);
u32 modCostumeList_Base(FighterKind kind, u32 costume);
GXColor* modCostumeList_Tint(FighterKind kind, u32 costume, GXColor* vanilla);
GXColor* modCostumeList_Outline(FighterKind kind, u32 costume,
                                GXColor* vanilla);
u8 modCostumeList_Voice(FighterKind kind, u32 costume);
HSD_Joint* modCostumeList_Hat(FighterKind kind, u32 costume, char** symbols,
                              HSD_Joint** cache);
s32 modCostumeList_Icon(CharacterKind ckind, s32 kind, s32 costume);

#endif
