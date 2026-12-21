/* Exercise the private Z binding path without opening a display. */
#include "../src/device.c"
#include <assert.h>
#include <stdio.h>

static IDirectDrawSurfaceVtbl methods;
static IDirectDrawSurface surface={&methods};
static DWORD buffer[25];
static DWORD *storage;
static int lost,stale;

static HRESULT WINAPI isLost(LPDIRECTDRAWSURFACE s)
{
    return lost ? DDERR_SURFACELOST : DD_OK;
}

static HRESULT WINAPI restore(LPDIRECTDRAWSURFACE s)
{
    lost=0;
    memset(storage,0,24*sizeof(DWORD));
    return DD_OK;
}

static HRESULT WINAPI fill(LPDIRECTDRAWSURFACE s,LPRECT r,LPDIRECTDRAWSURFACE src,
                           LPRECT from,DWORD flags,LPDDBLTFX fx)
{
    unsigned i;
    assert(flags&DDBLT_DEPTHFILL);
    if (!stale) for (i=0;i<3;i++) memset(storage+i*8,255,16);
    return DD_OK;
}

static HRESULT WINAPI lockZ(LPDIRECTDRAWSURFACE s,LPRECT r,LPDDSURFACEDESC desc,
                            DWORD flags,HANDLE event)
{
    desc->lpSurface=storage;
    desc->lPitch=32;
    return DD_OK;
}

static HRESULT WINAPI unlockZ(LPDIRECTDRAWSURFACE s,LPVOID p)
{
    return DD_OK;
}

static C3D_EC WINAPI setState(C3D_HRC context,C3D_ERSID id,C3D_PRSDATA value)
{
    return (C3D_EC)0;
}

int main(void)
{
    CIF_Device *d=&singleton;
    WORD *z;
    unsigned i;
    storage=(DWORD *)(((DWORD)buffer+7)&~7u);
    z=(WORD *)storage;
    methods.IsLost=isLost;
    methods.Restore=restore;
    methods.Blt=fill;
    methods.Lock=lockZ;
    methods.Unlock=unlockZ;
    d->z=&surface;
    d->ContextSetState=setState;
    d->stats.width=d->stats.pitch=8;
    d->stats.height=3;
    assert(makeDepth(d) && bindDepth(d,0));
    for (i=0;i<24;i++) assert(z[i]==65535);
    assert(!d->manualZ && z[24]==0);
    z[8]=123;
    assert(makeDepth(d) && bindDepth(d,0));
    assert(z[8]==123 && d->stats.zClears==1);
    lost=1;
    assert(makeDepth(d) && bindDepth(d,0));
    assert(z[8]==65535 && d->stats.zClears==2);
    /* A new draw pitch exposes words outside the previous CIF layout. */
    d->stats.pitch=16;
    z[33]=0;
    assert(bindDepth(d,0));
    assert(z[33]==65535 && d->stats.zClears==3);
    z[0]=0;
    stale=1;
    assert(bindDepth(d,1));
    assert(d->manualZ && z[0]==65535 && z[40]==0);
    puts("Depth padding, pass continuity, surface restoration and CPU fallback OK");
    return 0;
}
