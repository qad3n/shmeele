#include "drift.h"

#include "costume.h"
#include <melee/ft/types.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>

// world units a frame
#define kX 0.012f
#define kY 0.02f

// mirrors MARK in tools/costumepack.py and no vanilla file sets it
#define kLayer (1 << 30)

// set by add_layer in tools/costumepack.py
bool modDriftLayer(HSD_TObj* tobj) { return (tobj->flags & kLayer) != 0; }

// only the texture moves so nothing the game reads back changes
void modDriftUpdate(Fighter* fighter)
{
	u32 i;

	if (modCostumeBase(fighter->kind, fighter->costume_id) == fighter->costume_id)
		return;

	for (i = 0; i < fighter->dobj_list.count; i++)
	{
		HSD_MObj* mobj = fighter->dobj_list.data[i]->mobj;
		HSD_TObj* tobj = mobj != NULL ? mobj->tobj : NULL;

		for (; tobj != NULL; tobj = tobj->next)
		{
			if (tobj_coord(tobj) == TEX_COORD_SHADOW)
			{
				tobj->translate.x += kX;
				tobj->translate.y += kY;
				tobj->flags |= TEX_MTX_DIRTY;
			}
		}
	}
}
