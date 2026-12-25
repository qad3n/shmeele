#include "costumedrift.h"

#include "costumelist.h"
#include <melee/ft/types.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

/* world units a frame, slow enough to read as far away */
#define MOD_DRIFT_X 0.012F
#define MOD_DRIFT_Y 0.02F

/* mirrors MARK in tools/costumepack.py, a texture flag no vanilla file sets */
#define MOD_LAYER_FLAG (1 << 30)

/* the texture add_layer in tools/costumepack.py put last on a mesh */
bool modCostumeDrift_IsLayer(HSD_TObj* tobj)
{
    return (tobj->flags & MOD_LAYER_FLAG) != 0;
}

/* only add_layer in tools/costumepack.py gives a costume a projected texture,
 * and only the texture moves, so nothing the game reads back changes */
void modCostumeDrift_Update(Fighter* fp)
{
    u32 i;

    if (modCostumeList_Base(fp->kind, fp->costume_id) == fp->costume_id) {
        return;
    }
    for (i = 0; i < fp->dobj_list.count; i++) {
        HSD_MObj* mobj = fp->dobj_list.data[i]->mobj;
        HSD_TObj* tobj = mobj != NULL ? mobj->tobj : NULL;

        for (; tobj != NULL; tobj = tobj->next) {
            if (tobj_coord(tobj) == TEX_COORD_SHADOW) {
                tobj->translate.x += MOD_DRIFT_X;
                tobj->translate.y += MOD_DRIFT_Y;
                tobj->flags |= TEX_MTX_DIRTY;
            }
        }
    }
}
