/* Inspect the example's submissions without opening a display. */
#include <assert.h>
#include <stdio.h>
#include "cifcore.h"

void init_scene(void);
int draw_scene(CIF_Device *device);
static unsigned pass, failAt;

int CIF_SubmitBatches(CIF_Device *device, unsigned rgb, const CIF_Page *pages,
                      const CIF_Batch *b, unsigned count, unsigned short *pixels,
                      int *is565, unsigned actions)
{
    unsigned i;
    ++pass;
    assert(!pages && !pixels && !is565);
    assert(count == (pass == 1 ? 2u : 1u));
    for (i = 0; i < count; ++i) {
        const CIF_Vertex *v = b[i].vertices;
        assert(b[i].count == 6 && b[i].page == -1);
        assert(v[0].x == v[3].x && v[2].y == v[4].y);
        assert(v[0].s == 0 && v[2].s == 1 && v[5].t == 1);
    }
    if (pass == 1) {
        const CIF_Texture *t = b[1].texture;
        assert(actions == (CIF_CLEAR_COLOR | CIF_CLEAR_DEPTH));
        assert(b[0].flags == (CIF_DEPTH | CIF_WRITE_DEPTH));
        assert(b[1].flags == b[0].flags && !b[0].texture);
        assert(b[0].vertices[0].z == 10000 && b[1].vertices[0].z == 50000);
        assert(t && t->width == 64 && t->height == 64 && t->id && t->revision);
        assert(t->texels[0] != t->texels[8] && t->texels[0] == t->texels[512+8]);
    } else if (pass == 2) {
        assert(!actions && b->blend == CIF_MULTIPLY);
        assert(b->flags == (CIF_DEPTH | CIF_EQUAL) && b->vertices[0].z == 50000);
    } else {
        assert(pass == 3 && actions == CIF_FLIP);
        assert(b->flags == CIF_DEPTH && b->blend == CIF_ALPHA);
        assert(b->vertices[0].z == 30000 && b->vertices[0].a == 112);
    }
    return pass != failAt;
}

int main(void)
{
    init_scene();
    for (failAt = 0; failAt <= 3; ++failAt) {
        pass = 0;
        assert(draw_scene(NULL) == (failAt == 0));
        assert(pass == (failAt ? failAt : 3));
    }
    puts("Scene texture, depth, blending, pass order and failure handling OK");
    return 0;
}
