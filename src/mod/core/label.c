#include "label.h"

#include <melee/gm/forward.h>

#include <melee/lb/lb_00B0.h>
#include <sysdolphin/baselib/sislib.h>

#define GLYPH_HEIGHT 32.0f
#define MENU_FONT 0
#define MENU_CANVAS 1
/* a full mod page of Random Stage Select over the vanilla names is 18 KB */
#define MENU_HEAP 0x6000

/* the scenes that open the rules menus get room for the mod's own labels
 * since the text library stops the game when its heap is full */
bool modLabel_OpenHeap(u8 scene)
{
    switch (scene) {
    case GS_MENU:
    case GS_CSS:
    case GS_TOU_SETUP:
        HSD_SisLib_803A6048(MENU_HEAP);
        return true;
    default:
        return false;
    }
}

HSD_Text* modLabel_CreateBlank(s32 font, s32 canvas, f32 font_width,
                               f32 font_height)
{
    HSD_Text* text = HSD_SisLib_803A6754(font, canvas);

    text->font_size.x = font_width;
    text->font_size.y = font_height;
    text->default_kerning = true;
    return text;
}

HSD_Text* modLabel_Create(const char* str, f32 font_width, f32 font_height)
{
    HSD_Text* text =
        modLabel_CreateBlank(MENU_FONT, MENU_CANVAS, font_width, font_height);

    HSD_SisLib_803A6B98(text, 0.0f, 0.0f, "%s", str);
    return text;
}

/* matches the box of the game's menu description texts */
HSD_Text* modLabel_CreateDesc(f32 y, const char* first, const char* second)
{
    const f32 x = -9.5f;
    const f32 z = 17.0f;
    const f32 width = 364.68332f;
    const f32 height = 76.77544f;
    const f32 font_width = 0.031f;
    const f32 font_height = 0.042f;
    const f32 line_height = 34.0f;
    HSD_Text* text =
        modLabel_CreateBlank(MENU_FONT, MENU_CANVAS, font_width, font_height);

    text->pos_x = x;
    text->pos_y = y;
    text->pos_z = z;
    text->box_size_x = width;
    text->box_size_y = height;
    HSD_SisLib_803A6B98(text, 0.0f, 0.0f, "%s", first);
    if (second != NULL) {
        HSD_SisLib_803A6B98(text, 0.0f, line_height, "%s", second);
    }
    return text;
}

void modLabel_Free(HSD_Text** text)
{
    if (*text != NULL) {
        HSD_SisLib_803A5CC4(*text);
        *text = NULL;
    }
}

void modLabel_Place(HSD_Text* text, const Vec3* pos)
{
    /* glyphs hang below the text origin so lift by half a glyph */
    text->pos_x = pos->x;
    text->pos_y = -pos->y - text->font_size.y * GLYPH_HEIGHT / 2;
    text->pos_z = pos->z;
}

void modLabel_Follow(HSD_Text* text, HSD_JObj* jobj)
{
    Vec3 pos;

    lb_8000B1CC(jobj, NULL, &pos);
    modLabel_Place(text, &pos);
}
