#include "titlelogo.h"

#include <dolphin/os.h>
#include <melee/lb/lblanguage.h>
#include <melee/lb/lbspdisplay.h>
#include <mod/core/archive.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

/* joints of the word in the title model, in tree order */
enum {
    WORD_JOINT = 23,
    GLOW_JOINT = 24,
};

/* written by tools/titlelogo.py so both sides share this layout */
typedef struct modTitleLogo_Art {
    /* +0 */ HSD_ImageDesc* word[2]; /* image table of the word's animation */
    /* +8 */ HSD_ImageDesc* glow;
} modTitleLogo_Art;

static const char modTitleLogo_File[] = "GmTtMod.dat";
static const char modTitleLogo_Symbol[] = "modTitleLogoArt";

static modTitleLogo_Art* modTitleLogo_art;

/* the scene heap frees the archive with the title screen */
void modTitleLogo_Load(void)
{
    HSD_Archive* archive;

    modTitleLogo_art = NULL;
    if (!lbLang_IsSettingUS()) {
        return;
    }
    modTitleLogo_art =
        modArchive_Open(modTitleLogo_File, modTitleLogo_Symbol, &archive);
    if (modTitleLogo_art != NULL) {
        OSReport("mod: title logo loaded\n");
    }
}

/* the quad is centered on its joint so a wider image only needs a wider joint
 */
static HSD_TObj* modTitleLogo_Swap(HSD_JObj* root, int joint,
                                   HSD_ImageDesc* image)
{
    HSD_JObj* jobj;
    HSD_TObj* tobj;

    lb_80011E24(root, &jobj, joint, -1);
    tobj = HSD_JObjGetDObj(jobj)->mobj->tobj;
    HSD_JObjSetScaleX(jobj, (f32) image->width / tobj->imagedesc->width);
    tobj->imagedesc = image;
    return tobj;
}

/* call between adding the animation and its first frame */
void modTitleLogo_Apply(HSD_JObj* jobj)
{
    HSD_TObj* tobj;

    if (modTitleLogo_art == NULL) {
        return;
    }
    tobj = modTitleLogo_Swap(jobj, WORD_JOINT, modTitleLogo_art->word[0]);
    tobj->imagetbl = modTitleLogo_art->word;
    modTitleLogo_Swap(jobj, GLOW_JOINT, modTitleLogo_art->glow);
}
