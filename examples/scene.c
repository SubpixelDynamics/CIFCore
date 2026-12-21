#include "cifcore.h"

/* One texture for the lifetime of the scene. */
static unsigned short pixels[64 * 64];
static CIF_Texture wall = { pixels, 1, 1, 64, 64, 0 };

void init_scene(void)
{
    unsigned x, y;
    for (y = 0; y < 64; ++y)
        for (x = 0; x < 64; ++x)
            pixels[y * 64 + x] = ((x / 8) ^ (y / 8)) & 1 ? 0xffff : 0xa98f;
}

/* Two triangles with one copy of the texture across the rectangle. */
static void quad(CIF_Vertex *v, float left, float top, float right, float bottom,
                 float z, float r, float g, float b, float a)
{
    int i;
    for (i = 0; i < 4; ++i) {
        v[i].s = (i == 1 || i == 2) ? 1.0f : 0.0f;
        v[i].t = i >= 2 ? 1.0f : 0.0f;
        v[i].x = v[i].s ? right : left;
        v[i].y = v[i].t ? bottom : top;
        v[i].z = z;
        v[i].w = 1;
        v[i].r = r; v[i].g = g; v[i].b = b; v[i].a = a;
    }
    v[5] = v[3]; v[4] = v[2]; v[3] = v[0];
}

int draw_scene(CIF_Device *device)
{
    CIF_Vertex pillar[6], tiles[6], shade[6], glass[6];
    CIF_Batch opaque[2], shadow, pane;
    CIF_Batch base = { 0, 6, -1, CIF_OPAQUE, 0, CIF_DEPTH | CIF_WRITE_DEPTH };

    quad(pillar, 175, 20, 225, 280, 10000, 205, 110, 48, 255);
    quad(tiles, 40, 30, 360, 270, 50000, 255, 255, 255, 255);
    opaque[0] = opaque[1] = base;
    opaque[0].vertices = pillar;
    opaque[1].vertices = tiles;
    opaque[1].texture = &wall;
    if (!CIF_SubmitBatches(device, 0x101428, 0, opaque, 2, 0, 0,
                           CIF_CLEAR_COLOR | CIF_CLEAR_DEPTH)) return 0;

    /* Darken the wall only where its depth survived the first pass. */
    quad(shade, 130, 30, 270, 270, 50000, 128, 128, 128, 255);
    shadow = base;
    shadow.vertices = shade;
    shadow.flags = CIF_DEPTH | CIF_EQUAL;
    shadow.blend = CIF_MULTIPLY;
    if (!CIF_SubmitBatches(device, 0, 0, &shadow, 1, 0, 0, 0)) return 0;

    /* The glass is behind the pillar and in front of the wall. */
    quad(glass, 75, 80, 325, 220, 30000, 40, 165, 255, 112);
    pane = base;
    pane.vertices = glass;
    pane.flags = CIF_DEPTH;
    pane.blend = CIF_ALPHA;
    return CIF_SubmitBatches(device, 0, 0, &pane, 1, 0, 0, CIF_FLIP);
}
