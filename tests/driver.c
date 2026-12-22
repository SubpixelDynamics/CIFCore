/* Test the real device backend against each mockdrivers.dll build. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include "cifcore.h"
#include "mock.h"

static void report(const char *message)
{
    puts(message);
}

int main(void)
{
    static const CIF_Vertex vertices[3] = {
        {  4,  4, 10, 0, 0, 1, 255, 255, 255, 255 },
        { 36,  4, 10, 1, 0, 1, 255, 255, 255, 255 },
        {  4, 36, 10, 0, 1, 1, 255, 255, 255, 255 }
    };
    CIF_Batch batch = { vertices, 3, -1, CIF_OPAQUE, NULL, CIF_DEPTH | CIF_WRITE_DEPTH };
#ifdef CIF_MOCK_GLIDE
    static const unsigned colors[256] = { 0, 0x112233 };
    static const unsigned char indices[32*32] = { 1 };
    static const CIF_IndexedTexture image = { { NULL, 1, 1, 32, 32, NULL }, indices, colors };
#endif
    CIF_Device *device;
    HWND window = CreateWindowA("STATIC", "CIF test", WS_POPUP, 0, 0,
                                MOCK_WIDTH, MOCK_HEIGHT, NULL, NULL, NULL, NULL);
    HMODULE dll = LoadLibraryA("mockdrivers.dll");
    MockCounters *m;
    int i;
    assert(window && dll);
    m = (MockCounters *)GetProcAddress(dll, "counters");
    assert(m);
    m->fixture = MOCK_ARCHIVE;
    device = CIF_Open(window, MOCK_WIDTH, MOCK_HEIGHT, report);
    assert(device);
#ifdef CIF_MOCK_GLIDE
    batch.texture = &image.base;
    batch.flags |= CIF_MAP_CI8 | CIF_CLAMP_S;
#endif
    for (i = 0; i < 3; ++i)
        assert(CIF_PresentBatches(device, 0, NULL, &batch, 1, NULL, NULL));
    assert(m->flips == 3 && m->depthBinds == 3 && m->depthAttempts == 3);
#ifdef CIF_MOCK_GLIDE
    assert(m->livePalettes == 1 && CIF_GetIndexedStats(device)->uploads == 1);
    assert(CIF_SubmitBatches(device, 0, NULL, &batch, 1, NULL, NULL, 0));
    assert(m->flips == 3 && m->depthBinds == 4 && CIF_GetStats(device)->zClears == 3);
#endif
    assert(CIF_PresentBatches(device, 0, NULL, &batch, 1, NULL, NULL));
    assert(m->flips == 4 && CIF_GetStats(device)->zClears == 4);
#ifdef CIF_MOCK_GLIDE
    {
        CIF_IndexedTexture second=image;
        CIF_Vertex offset[3];
        CIF_Batch list[3];
        CIF_PassProfile timing;
        second.base.id=2;
        for(i=0;i<3;++i){
            offset[i]=vertices[i];offset[i].x+=64;
            list[i]=batch;
        }
        list[1].texture=&second.base;
        list[1].vertices=offset;
        CIF_SetPassProfile(device,&timing);
        assert(CIF_SubmitBatches(device,0,NULL,list,3,NULL,NULL,0));
        assert(timing.lists==3 && !timing.merged && timing.switches==3);
        assert(CIF_SubmitBatches(device,0,NULL,list,3,NULL,NULL,CIF_COALESCE));
        assert(timing.lists==2 && timing.merged==1 && timing.switches==2);
        list[1].vertices=vertices;
        assert(CIF_SubmitBatches(device,0,NULL,list,3,NULL,NULL,CIF_COALESCE));
        assert(timing.lists==3 && !timing.merged);
        list[1].vertices=offset;list[1].blend=CIF_ALPHA;
        assert(CIF_SubmitBatches(device,0,NULL,list,3,NULL,NULL,CIF_COALESCE));
        assert(timing.lists==3 && !timing.merged);
        assert(CIF_SubmitBatches(device,0,NULL,NULL,0,NULL,NULL,CIF_FLIP));
        assert(!timing.lists && !timing.states && m->flips==5);
        CIF_SetPassProfile(device,NULL);
    }
#endif
    CIF_Close(device);
    assert(!m->objects && !m->livePalettes);
    printf("Mock driver %dx%d: %d draws, %d flips OK\n", MOCK_WIDTH, MOCK_HEIGHT,
           m->draws, m->flips);
    FreeLibrary(dll);
    DestroyWindow(window);
    return 0;
}
