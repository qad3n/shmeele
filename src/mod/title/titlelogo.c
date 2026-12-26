#include "titlelogo.h"

#include <melee/lb/lblanguage.h>
#include <melee/lb/lbspdisplay.h>
#include <mod/core/archive.h>
#include <mod/core/log.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

// joints of the title model in tree order
#define kWordJoint 23
#define kGlowJoint 24

// written by tools/titlelogo.py so both sides share this layout
typedef struct Art
{
	/* +0 */ HSD_ImageDesc* word[2];
	/* +8 */ HSD_ImageDesc* glow;
} Art;

static const char kFile[] = "GmTtMod.dat";
static const char kSymbol[] = "modTitleLogoArt";

static Art* g_art;

// the quad is centered on its joint so a wider image only needs a wider joint
static HSD_TObj* swap(HSD_JObj* root, s32 joint, HSD_ImageDesc* image)
{
	HSD_JObj* jobj;
	HSD_TObj* tobj;

	lb_80011E24(root, &jobj, joint, -1);
	tobj = HSD_JObjGetDObj(jobj)->mobj->tobj;
	HSD_JObjSetScaleX(jobj, (f32)image->width / tobj->imagedesc->width);
	tobj->imagedesc = image;
	return tobj;
}

// the scene heap frees the archive with the title screen
void modTitleLogoLoad(void)
{
	HSD_Archive* archive;

	g_art = NULL;

	if (!lbLang_IsSettingUS())
	{
		modLogDebug("title logo stays vanilla, language is not us");
		return;
	}

	g_art = modArchiveOpen(kFile, kSymbol, &archive);
	if (g_art != NULL)
		modLogInfo("title logo loaded");
}

// has to run between adding the animation and its first frame
void modTitleLogoApply(HSD_JObj* jobj)
{
	HSD_TObj* tobj;

	if (g_art == NULL)
		return;

	tobj = swap(jobj, kWordJoint, g_art->word[0]);
	tobj->imagetbl = g_art->word;
	swap(jobj, kGlowJoint, g_art->glow);
}
