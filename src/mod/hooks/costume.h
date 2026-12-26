#ifndef MOD_HOOKS_COSTUME_H
#define MOD_HOOKS_COSTUME_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <Runtime/platform.h>

#include <melee/ft/forward.h>
#include <melee/gm/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/gx/GXStruct.h>

	void costume_boot(void);
	void costume_sync(u8 mode);
	u8 costume_colors(u8 ckind);
	u32 costume_base(FighterKind kind, u32 costume);
	GXColor* costume_tint(FighterKind kind, u32 costume, GXColor* vanilla);
	GXColor* costume_outline(FighterKind kind, u32 costume, GXColor* vanilla);
	HSD_Joint* costume_hat(FighterKind kind, u32 costume, char** symbols, HSD_Joint** cache);
	s32 costume_icon(CharacterKind ckind, s32 kind, s32 costume);

#ifdef __cplusplus
}
#endif

#endif
