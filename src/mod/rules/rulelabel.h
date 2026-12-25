#ifndef MOD_RULELABEL_H
#define MOD_RULELABEL_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#define RULE_LABEL_PIECES 8

/* baked row label textures of the rules menus, in image table order */
typedef enum ModRuleSheet {
    SHEET_HANDICAP = 3,
    SHEET_STAGE_SELECTION = 5,
    SHEET_FRIENDLY_FIRE = 9,
    SHEET_SELF_DESTRUCTS = 12,
    SHEET_RANDOM_STAGE = 13,
    SHEET_COUNT,
    SHEET_DRAWN_Z = SHEET_COUNT, ///< no vanilla label has a z
} ModRuleSheet;

/* a run of letters cut from a vanilla label */
typedef struct ModRulePiece {
    u8 sheet;
    u8 x;
    u8 width; ///< 0 ends the list
    u8 gap;   ///< empty columns before it
} ModRulePiece;

/* wider art than the vanilla 152 is squeezed onto the same quad */
typedef struct ModRuleArt {
    u16 width; ///< a multiple of 8
    ModRulePiece pieces[RULE_LABEL_PIECES];
} ModRuleArt;

bool modRuleLabel_Apply(s32 slot, const ModRuleArt* art, HSD_JObj* jobj);

#endif
