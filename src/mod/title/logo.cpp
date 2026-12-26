#include "logo.h"

#include <mod/core/archive.h>
#include <mod/core/log.h>

extern "C"
{
#include <melee/lb/lblanguage.h>
#include <melee/lb/lbspdisplay.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>
}

namespace logo
{
	namespace
	{
		// joints of the title model in tree order
		const s32 kWord = 23;
		const s32 kGlow = 24;

		// written by tools/titlelogo.py
		struct Art
		{
			/* +0 */ HSD_ImageDesc* word[2];
			/* +8 */ HSD_ImageDesc* glow;
		};

		const char kFile[] = "GmTtMod.dat";
		const char kSymbol[] = "logoArt";

		Art* g_art;

		// the quad is centered on its joint
		HSD_TObj* swap(HSD_JObj* root, s32 joint, HSD_ImageDesc* image)
		{
			HSD_JObj* jobj;

			lb_80011E24(root, &jobj, joint, -1);

			HSD_TObj* tobj = HSD_JObjGetDObj(jobj)->mobj->tobj;
			HSD_JObjSetScaleX(jobj, static_cast<f32>(image->width) / tobj->imagedesc->width);

			tobj->imagedesc = image;
			return tobj;
		}
	}

	// freed with the title scene heap
	void load()
	{
		HSD_Archive* archive;

		g_art = NULL;

		if (!lbLang_IsSettingUS())
		{
			log::debug("title logo stays vanilla, language is not us");
			return;
		}

		g_art = archive::open<Art>(kFile, kSymbol, archive);
		if (g_art != NULL)
			log::info("title logo loaded");
	}

	// runs between adding the animation and first frame
	void apply(HSD_JObj* jobj)
	{
		if (g_art == NULL)
			return;

		HSD_TObj* tobj = swap(jobj, kWord, g_art->word[0]);
		tobj->imagetbl = g_art->word;

		swap(jobj, kGlow, g_art->glow);
	}
}
