#ifndef MOD_STAGELIST_H
#define MOD_STAGELIST_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <sysdolphin/baselib/forward.h>

/* mod stage ids sit past stage_id_map and stop before St_Kind_Unk328 */
#define MOD_STAGE_KIND_FIRST 286
#define MOD_STAGE_MAX 42
#define MOD_STAGE_NAME_SIZE 24
#define MOD_STAGE_PAGE_MAX 8

/* the stage keeps the hazards of the stage it is built on */
#define MOD_STAGE_HAZARDS (1 << 0)
/* the pack's own init sets stage_info.unk8C.b5 which changes respawns */
#define MOD_STAGE_RESPAWN (1 << 1)
#define MOD_STAGE_NO_SET (-1)
/* the index of a stage that is not a mod stage */
#define MOD_STAGE_NONE (-1)

/* written by tools/stagepack.py so both sides share this layout */
typedef struct modStageList_Row {
    /* +0 */ s16 base; /* StKind whose code and param rows the archive uses */
    /* +2 */ u8 tracks;
    /* +3 */ u8 flags;
    /* +4 */ u8 sets;   /* nonzero runs the generic init on that many sets */
    /* +5 */ s8 sky;    /* set drawn as the far backdrop */
    /* +6 */ s8 lights; /* set giving lights and fog to a generic init */
    /* +7 */ u8 collision; /* bit per set a generic init binds */
    /* +8 */ char name[MOD_STAGE_NAME_SIZE];
    /* +20 */ u8 page; /* group the stage select pages by, rows come sorted */
    /* +21 */ u8 pad[3];
} modStageList_Row;

s32 modStageList_Count(void);
StKind modStageList_Kind(s32 index);
s32 modStageList_Index(StKind kind);
const modStageList_Row* modStageList_Find(StKind kind);
const char* modStageList_Name(s32 index);
s32 modStageList_Pages(s32 size);
s32 modStageList_Page(s32 size, s32 page, s32* first);
s32 modStageList_PageOf(s32 size, s32 index);
const char* modStageList_PageName(s32 index);
HSD_ImageDesc* modStageList_Icon(s32 index);
HSD_ImageDesc* modStageList_Banner(s32 index);
void modStageList_Load(void);
void modStageList_LoadArt(bool wanted);
void modStageList_UnloadArt(void);

#endif
