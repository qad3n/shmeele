#ifndef MOD_RULES_RULEPLUS_H
#define MOD_RULES_RULEPLUS_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnruleplus.h>

bool modRulePlusOwns(u8 row);
u8 modRulePlusTemplate(u8 row);
bool modRulePlusOpensStages(u8 row, u8 value);
u8 modRulePlusReturnRow(void);
void modRulePlusLoad(MenuRulesPlusData* data);
void modRulePlusSave(MenuRulesPlusData* data);
HSD_Text* modRulePlusCreateDesc(u8 row, u8 confirmed);
void modRulePlusSetLabel(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj);
void modRulePlusUpdateLabels(HSD_GObj* gobj, bool recolor);
HSD_JObj* modRulePlusSlot(MenuRulesPlusData* data, s32 visible);
void modRulePlusCreateSlot(MenuRulesPlusData* data, s32 visible);
s32 modRulePlusClamp(s32 visible);
void modRulePlusSpreadSlots(MenuRulesPlusData* data);

#endif
