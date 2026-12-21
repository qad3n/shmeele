#ifndef MOD_RULEPLUS_H
#define MOD_RULEPLUS_H

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnruleplus.h>

bool modRulePlus_IsModRow(u8 row);
u8 modRulePlus_TemplateRow(u8 row);
bool modRulePlus_OpensStageSw(u8 row, u8 value);
u8 modRulePlus_ReturnRow(void);
void modRulePlus_Load(MenuRulesPlusData* data);
void modRulePlus_Save(MenuRulesPlusData* data);
HSD_Text* modRulePlus_CreateDesc(u8 row, u8 confirmed);
void modRulePlus_SetLabelJoint(MenuRulesPlusData* data, u8 row,
                               HSD_JObj* jobj);
void modRulePlus_UpdateLabels(HSD_GObj* gobj, bool recolor);
HSD_JObj* modRulePlus_GetSlot(MenuRulesPlusData* data, s32 visible);
void modRulePlus_CreateSlot(MenuRulesPlusData* data, s32 visible);
s32 modRulePlus_ClampVisible(s32 visible);
void modRulePlus_SpreadSlots(MenuRulesPlusData* data);

#endif
