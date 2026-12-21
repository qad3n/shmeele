#ifndef MELEE_MN_RULEPLUS_H
#define MELEE_MN_RULEPLUS_H

#include <melee/mn/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <melee/mn/types.h>

enum RulePlusOption {
    RULEPLUS_TIME_LIMIT,
    RULEPLUS_FRIENDLY_FIRE,
    RULEPLUS_PAUSE,
    RULEPLUS_SCORE,
    RULEPLUS_SD_PENALTY,
    RULEPLUS_STAGE_SELECT,
#ifndef MUST_MATCH
    RULEPLUS_STAGE_HAZARDS,
    RULEPLUS_STAGE_FIRST,
#endif
    RULEPLUS_COUNT,
};

#ifndef MUST_MATCH
/* rows from the hazards row on are mod rows without baked label art */
#define RULEPLUS_MOD_COUNT (RULEPLUS_COUNT - RULEPLUS_STAGE_HAZARDS)
#endif

typedef struct _MenuRulesPlusData {
    MenuKind8 menu_kind;
    u8 hovered_selection;
    union _MenuRulesPlusData_rule_values {
        struct _MenuRulesPlusData_rule_values_x0 {
            u8 time_limit;
            u8 friendly_fire;
            u8 pause;
            u8 score;
            u8 sd_penalty;
#ifndef MUST_MATCH
            u8 stage_select;
            u8 stage_hazards;
            u8 stage_first;
#endif
        } x0;
#ifdef MUST_MATCH
        u8 values[5];
#else
        u8 values[RULEPLUS_COUNT];
#endif
    } rule_values;
    u8 x7;
    MenuState8 state;
    HSD_JObj* xC[10]; ///< layout tree?
#ifdef MUST_MATCH
    HSD_JObj* x34[6][7];
#else
    HSD_JObj* x34[RULEPLUS_COUNT][7];
#endif
    HSD_Text* description;
#ifndef MUST_MATCH
    HSD_JObj* extra_slot;
    HSD_JObj* mod_label_jobjs[RULEPLUS_MOD_COUNT];
    HSD_Text* mod_labels[RULEPLUS_MOD_COUNT];
#endif
} MenuRulesPlusData;

typedef struct mn_803ED1D0_t {
    u16 x0[7]; ///< option jobj mapping?
    u16 pad_E;
    u16 x10[6]; ///< value jobj mapping?
    float text_start_frames[12];
    AnimLoopSettings x4C;
    AnimLoopSettings x58;
    AnimLoopSettings x64[2]; ///< [0] = unselected, [1] = selected (non-stage)
    AnimLoopSettings x7C[2]; ///< [0] = unselected, [1] = selected (stage)
    AnimLoopSettings x94;
} mn_803ED1D0_t;
ASSERT_SIZE(mn_803ED1D0_t, 0xA0);

/* 23201C */ void fn_8023201C(HSD_GObj*);
/* 232458 */ AnimLoopSettings* mn_80232458(u8, u8, u8);
/* 2324E4 */ void mn_802324E4(u8, MenuRulesPlusData*);
/* 232660 */ void mn_80232660(HSD_GObj*, HSD_JObj*, u8);
/* 2327A4 */ void mn_802327A4(HSD_GObj*, u32, u32);
/* 232D4C */ void mn_80232D4C(HSD_GObj*, u32, u32);
/* 232F44 */ void fn_80232F44(HSD_GObj*);
/* 233218 */ HSD_GObj* mn_80233218(MenuState);
/* 2339FC */ void mn_802339FC(void);

#endif
