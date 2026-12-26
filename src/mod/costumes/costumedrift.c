#include "costumedrift.h"

#include "costumelist.h"
#include <melee/ft/types.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

// world units a frame
#define kDriftX 0.012f
#define kDriftY 0.02f

// mirrors MARK in tools/costumepack.py and no vanilla file sets it
#define kLayerFlag (1 << 30)

// set by add_layer in tools/costumepack.py
bool modCostumeDriftLayer(HSD_TObj* tobj) { return (tobj->flags & kLayerFlag) != 0; }

// only the texture moves so nothing the game reads back changes
void modCostumeDriftUpdate(Fighter* fighter)
{
	u32 i;

	if (modCostumeListBase(fighter->kind, fighter->costume_id) == fighter->costume_id)
		return;

	for (i = 0; i < fighter->dobj_list.count; i++)
	{
		HSD_MObj* mobj = fighter->dobj_list.data[i]->mobj;
		HSD_TObj* tobj = mobj != NULL ? mobj->tobj : NULL;

		for (; tobj != NULL; tobj = tobj->next)
		{
			if (tobj_coord(tobj) == TEX_COORD_SHADOW)
			{
				tobj->translate.x += kDriftX;
				tobj->translate.y += kDriftY;
				tobj->flags |= TEX_MTX_DIRTY;
			}
		}
	}
}
