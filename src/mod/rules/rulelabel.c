#include "rulelabel.h"

#include <string.h>

#include <dolphin/gx.h>
#include <dolphin/os.h>
#include <melee/lb/lblanguage.h>
#include <melee/mn/mnruleplus.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

#define SHEET_WIDTH 152
#define SHEET_HEIGHT 16
#define ART_WIDTH_MAX 176
/* an I4 tile is 8 by 8 texels in 32 bytes */
#define TILE_SIZE 8
#define TILE_BYTES 32
#define ART_BYTES (ART_WIDTH_MAX * SHEET_HEIGHT / 2)

#define Z_TOP 4
#define Z_WIDTH 10
#define Z_HEIGHT 11

/* I4 levels at the stroke weight and baseline of the vanilla letters */
static const u8 modRuleLabel_Z[Z_HEIGHT][Z_WIDTH] = {
    { 11, 15, 15, 15, 15, 15, 15, 15, 15, 9 },
    { 11, 15, 15, 15, 15, 15, 15, 15, 15, 9 },
    { 0, 0, 0, 0, 1, 12, 15, 15, 15, 4 },
    { 0, 0, 0, 0, 10, 15, 15, 15, 6, 0 },
    { 0, 0, 0, 8, 15, 15, 15, 8, 0, 0 },
    { 0, 0, 6, 15, 15, 15, 10, 0, 0, 0 },
    { 0, 4, 15, 15, 15, 12, 0, 0, 0, 0 },
    { 3, 14, 15, 15, 13, 1, 0, 0, 0, 0 },
    { 13, 15, 15, 15, 10, 8, 8, 8, 8, 5 },
    { 15, 15, 15, 15, 15, 15, 15, 15, 15, 9 },
    { 8, 8, 8, 8, 8, 8, 8, 8, 8, 5 },
};

static u8
    modRuleLabel_texels[RULEPLUS_MOD_COUNT][ART_BYTES] ATTRIBUTE_ALIGN(32);
static HSD_ImageDesc modRuleLabel_images[RULEPLUS_MOD_COUNT];

static s32 modRuleLabel_TexelByte(s32 width, s32 x, s32 y)
{
    s32 tile = y / TILE_SIZE * (width / TILE_SIZE) + x / TILE_SIZE;

    return tile * TILE_BYTES + y % TILE_SIZE * (TILE_SIZE / 2) +
           x % TILE_SIZE / 2;
}

static u8 modRuleLabel_ReadSheet(const HSD_ImageDesc* image, s32 x, s32 y)
{
    const u8* texels = (const u8*) image->image_ptr;
    u8 pair = texels[modRuleLabel_TexelByte(SHEET_WIDTH, x, y)];

    return x % 2 == 0 ? pair >> 4 : pair & 0xF;
}

static u8 modRuleLabel_ReadZ(s32 x, s32 y)
{
    s32 row = y - Z_TOP;

    return row >= 0 && row < Z_HEIGHT ? modRuleLabel_Z[row][x] : 0;
}

static void modRuleLabel_CopyPiece(u8* texels, s32 width, s32 left,
                                   const ModRulePiece* piece,
                                   HSD_ImageDesc** sheets)
{
    s32 x;
    s32 y;

    for (y = 0; y < SHEET_HEIGHT; y++) {
        for (x = 0; x < piece->width; x++) {
            u8 level = piece->sheet == SHEET_DRAWN_Z
                           ? modRuleLabel_ReadZ(piece->x + x, y)
                           : modRuleLabel_ReadSheet(sheets[piece->sheet],
                                                    piece->x + x, y);
            s32 column = left + x;

            texels[modRuleLabel_TexelByte(width, column, y)] |=
                column % 2 == 0 ? level << 4 : level;
        }
    }
}

static bool modRuleLabel_IsSheet(const HSD_ImageDesc* image)
{
    return image != NULL && image->width == SHEET_WIDTH &&
           image->height == SHEET_HEIGHT && image->format == GX_TF_I4;
}

static bool modRuleLabel_Build(s32 slot, const ModRuleArt* art,
                               HSD_ImageDesc** sheets)
{
    u8* texels = modRuleLabel_texels[slot];
    HSD_ImageDesc* image = &modRuleLabel_images[slot];
    s32 left = 0;
    s32 i;

    for (i = 0; i < RULE_LABEL_PIECES && art->pieces[i].width != 0; i++) {
        u8 sheet = art->pieces[i].sheet;

        if (sheet != SHEET_DRAWN_Z && !modRuleLabel_IsSheet(sheets[sheet])) {
            OSReport("mod: rule label %d has no vanilla letters\n", slot);
            return false;
        }
    }
    memset(texels, 0, ART_BYTES);
    for (i = 0; i < RULE_LABEL_PIECES && art->pieces[i].width != 0; i++) {
        left += art->pieces[i].gap;
        modRuleLabel_CopyPiece(texels, art->width, left, &art->pieces[i],
                               sheets);
        left += art->pieces[i].width;
    }
    DCStoreRange(texels, ART_BYTES);

    *image = *sheets[art->pieces[0].sheet];
    image->image_ptr = (HSD_ImageData*) texels;
    image->width = art->width;
    return true;
}

/* puts the label on a row's own text joint, false when the menu art is not
 * the english one the letters are cut from */
bool modRuleLabel_Apply(s32 slot, const ModRuleArt* art, HSD_JObj* jobj)
{
    HSD_TObj* tobj = HSD_JObjGetDObj(jobj)->mobj->tobj;

    if (!lbLang_IsSavedLanguageUS()) {
        return false;
    }
    if (modRuleLabel_images[slot].image_ptr == NULL &&
        !modRuleLabel_Build(slot, art, tobj->imagetbl))
    {
        return false;
    }
    tobj->imagedesc = &modRuleLabel_images[slot];
    return true;
}
