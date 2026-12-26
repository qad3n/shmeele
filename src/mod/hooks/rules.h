#ifndef MOD_HOOKS_RULES_H
#define MOD_HOOKS_RULES_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnruleplus.h>

	bool rules_owns(u8 row);
	u8 rules_source(u8 row);
	bool rules_opens(u8 row, u8 value);
	u8 rules_origin(void);
	void rules_load(MenuRulesPlusData* data);
	void rules_save(MenuRulesPlusData* data);
	HSD_Text* rules_desc(u8 row, u8 confirmed);
	void rules_label(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj);
	void rules_update(HSD_GObj* gobj, bool recolor);
	HSD_JObj* rules_slot(MenuRulesPlusData* data, s32 visible);
	void rules_extend(MenuRulesPlusData* data, s32 visible);
	s32 rules_clamp(s32 visible);
	void rules_spread(MenuRulesPlusData* data);

#ifdef __cplusplus
}
#endif

#endif
