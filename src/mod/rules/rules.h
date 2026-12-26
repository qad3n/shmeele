#ifndef MOD_RULES_RULES_H
#define MOD_RULES_RULES_H

extern "C"
{
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#include <melee/mn/mnruleplus.h>
}

namespace rules
{
	bool owns(u8 row);
	u8 source(u8 row);
	bool opens(u8 row, u8 value);
	u8 origin();
	void load(MenuRulesPlusData* data);
	void save(MenuRulesPlusData* data);
	HSD_Text* desc(u8 row, u8 confirmed);
	void label(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj);
	void update(HSD_GObj* gobj, bool recolor);
	HSD_JObj* slot(MenuRulesPlusData* data, s32 visible);
	void extend(MenuRulesPlusData* data, s32 visible);
	s32 clamp(s32 visible);
	void spread(MenuRulesPlusData* data);
}

#endif
