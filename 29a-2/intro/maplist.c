/*
 * maplist.c - CMapList, 12300-126ad: all pixmaps by name.
 */
#include "exo.h"

static const char *const s_maplist_errors[] = {             /* 53808 */
    "Can't read pixmap file!",
    "Invalid name used to the pixmap!"
};

static void Map_Ctor(void *p) { CMap_Construct((CMap *)p); }
static void Map_Dtor(void *p) { CMap_Destruct((CMap *)p); }

static const CArrayType s_map_type = { sizeof(CMap), Map_Ctor, Map_Dtor };  /* 52f0c */

#define MAP_AT(self, i) ((CMap *)(self)->maps.data + (i))

/* 12300 */
CMapList *CMapList_Construct(CMapList *self)
{
    CError_Construct(&self->base, "CMapList", s_maplist_errors);
    CArray_Construct(&self->maps, &s_map_type, 0x40);
    return self;
}

/* 12374 */
void CMapList_Destruct(CMapList *self)
{
    CArray_Clear(&self->maps, &s_map_type);
    CArray_Destruct(&self->maps, &s_map_type);
}

/* 123e4 */
void CMapList_Clear(CMapList *self)
{
    CArray_Clear(&self->maps, &s_map_type);
}

/* 12440 - a map already loaded with the same size and format is shared */
CMap *CMapList_Load(CMapList *self, const char *name, int w, int h, int format)
{
    int i;

    for (i = 0; i < self->maps.count; i++) {
        CMap *map = MAP_AT(self, i);

        if (Name_Equal(name, map->name) && map->format == format &&
            map->width == w && map->height == h)
            return map;
    }
    i = CArray_Add(&self->maps, &s_map_type, NULL);
    if (!CMap_LoadJpeg(MAP_AT(self, i), name, w, h, format)) {
        self->base.error = 0;
        return NULL;
    }
    return MAP_AT(self, i);
}

/* 1250c - a 565 map over the pixels of a window, so that one effect can read
 * what another draws.  CMapList_Destruct later frees those pixels. */
CMap *CMapList_FromWindow(CMapList *self, const char *name, CWindow *win)
{
    POINT origin;

    origin.x = 0;
    origin.y = 0;
    return CMapList_Create(self, name, win->width, win->height, MAP_565,
                           CWindow_GetPtr(win, &origin, 1));     /* inlined */
}

/* 125f4 */
CMap *CMapList_Create(CMapList *self, const char *name, int w, int h, int format,
                      void *data)
{
    int i;

    for (i = 0; i < self->maps.count; i++)
        if (Name_Equal(name, MAP_AT(self, i)->name)) {
            self->base.error = 1;
            return NULL;
        }
    i = CArray_Add(&self->maps, &s_map_type, NULL);
    if (!CMap_Create(MAP_AT(self, i), name, w, h, format, data)) {
        self->base.error = 0;
        return NULL;
    }
    return MAP_AT(self, i);
}
