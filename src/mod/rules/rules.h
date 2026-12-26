#ifndef MOD_RULES_RULES_H
#define MOD_RULES_RULES_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnruleplus.h>

bool modRulesOwns(u8 row);
u8 modRulesTemplate(u8 row);
bool modRulesOpens(u8 row, u8 value);
u8 modRulesOrigin(void);
void modRulesLoad(MenuRulesPlusData* data);
void modRulesSave(MenuRulesPlusData* data);
HSD_Text* modRulesDesc(u8 row, u8 confirmed);
void modRulesLabel(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj);
void modRulesUpdate(HSD_GObj* gobj, bool recolor);
HSD_JObj* modRulesSlot(MenuRulesPlusData* data, s32 visible);
void modRulesExtend(MenuRulesPlusData* data, s32 visible);
s32 modRulesClamp(s32 visible);
void modRulesSpread(MenuRulesPlusData* data);

#endif
