#ifndef MOD_RULES_RULELABEL_H
#define MOD_RULES_RULELABEL_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#define kRulePieces 8

// values index the image table of the rules menus
typedef enum RuleSheet
{
	RuleSheetHandicap = 3,
	RuleSheetStageSelection = 5,
	RuleSheetFriendlyFire = 9,
	RuleSheetSelfDestructs = 12,
	RuleSheetRandomStage = 13,
	RuleSheetCount,
	RuleSheetDrawnZ = RuleSheetCount,
} RuleSheet;

typedef struct RulePiece
{
	u8 sheet;
	u8 x;

	// zero ends the list
	u8 width;
	u8 gap;
} RulePiece;

// art wider than the vanilla 152 is squeezed onto the same quad
typedef struct RuleArt
{
	// has to be a multiple of 8
	u16 width;
	RulePiece pieces[kRulePieces];
} RuleArt;

bool modRuleLabelApply(s32 slot, const RuleArt* art, HSD_JObj* jobj);

#endif
