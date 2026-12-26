#include "costume.h"

#include <mod/costumes/costume.h>

extern "C"
{
	void costume_boot() { costume::boot(); }
	void costume_sync(u8 mode) { costume::sync(mode); }
	u8 costume_colors(u8 ckind) { return costume::colors(ckind); }
	u32 costume_base(FighterKind kind, u32 costume) { return costume::base(kind, costume); }
	GXColor* costume_tint(FighterKind kind, u32 costume, GXColor* vanilla) { return costume::tint(kind, costume, vanilla); }
	GXColor* costume_outline(FighterKind kind, u32 costume, GXColor* vanilla) { return costume::outline(kind, costume, vanilla); }
	HSD_Joint* costume_hat(FighterKind kind, u32 costume, char** symbols, HSD_Joint** cache) { return costume::hat(kind, costume, symbols, cache); }
	s32 costume_icon(CharacterKind ckind, s32 kind, s32 costume) { return costume::icon(ckind, kind, costume); }
}
