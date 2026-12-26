#include "rules.h"

#include <mod/rules/rules.h>

extern "C"
{
	bool rules_owns(u8 row) { return rules::owns(row); }
	u8 rules_source(u8 row) { return rules::source(row); }
	bool rules_opens(u8 row, u8 value) { return rules::opens(row, value); }
	u8 rules_origin() { return rules::origin(); }
	void rules_load(MenuRulesPlusData* data) { rules::load(data); }
	void rules_save(MenuRulesPlusData* data) { rules::save(data); }
	HSD_Text* rules_desc(u8 row, u8 confirmed) { return rules::desc(row, confirmed); }
	void rules_label(MenuRulesPlusData* data, u8 row, HSD_JObj* jobj) { rules::label(data, row, jobj); }
	void rules_update(HSD_GObj* gobj, bool recolor) { rules::update(gobj, recolor); }
	HSD_JObj* rules_slot(MenuRulesPlusData* data, s32 visible) { return rules::slot(data, visible); }
	void rules_extend(MenuRulesPlusData* data, s32 visible) { rules::extend(data, visible); }
	s32 rules_clamp(s32 visible) { return rules::clamp(visible); }
	void rules_spread(MenuRulesPlusData* data) { rules::spread(data); }
}
