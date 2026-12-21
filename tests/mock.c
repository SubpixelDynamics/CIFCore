/* Strict in-memory drivers for the hidden-window test only. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#include <ati3dcif.h>
#include <stdio.h>
#include <float.h>
#include "mock.h"

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"driver check failed at %d: %s\n",__LINE__,#x); ExitProcess(2); } } while(0)
static int compareZ;
MockCounters counters;
static IDirectDrawVtbl dv;
static IDirectDrawSurfaceVtbl sv;
static IDirectDraw dd = { &dv };
static IDirectDrawSurface front = { &sv }, back = { &sv };
static int exclusive, mode, initialized, context, rendering, locked, state;
enum { Z_STRIDE=MOCK_WIDTH==640 ? 768 : 464 };
enum { DRAW_STRIDE=MOCK_WIDTH+16 };
static WORD pixels[DRAW_STRIDE*MOCK_HEIGHT];
static IDirectDrawSurface texture = { &sv };
/* The last visible CIF pixel lies in the middle of DirectDraw padding.
   Verify that clearing it leaves the following guard word untouched. */
enum { Z_END=(MOCK_HEIGHT-1)*DRAW_STRIDE+MOCK_WIDTH };
static WORD texels[512*512],zbuffer[Z_STRIDE*MOCK_HEIGHT],arena[1024*1280];
static IDirectDrawSurface depth={ &sv }, maps={ &sv };
static int zAttached, zState, boundZ;
static int registered, selected, enabled;
C3D_EC WINAPI ATI3DCIF_TexturePaletteCreate(C3D_ECI_TMAP_TYPE kind,void *data,C3D_PHTXPAL out)
{
    REQUIRE(!rendering && data);
#ifdef CIF_MOCK_GLIDE
    if (kind==C3D_ECI_TMAP_8BIT) {
        C3D_PALETTENTRY *pal=(C3D_PALETTENTRY *)data;
        REQUIRE(pal[0].flags==C3D_LOAD_PALETTE_ENTRY);
        REQUIRE(pal[1].r==0x11 && pal[1].g==0x22 && pal[1].b==0x33);
    } else {
        REQUIRE(kind==C3D_ECI_TMAP_VQ);
    }
#else
    REQUIRE(kind==C3D_ECI_TMAP_VQ);
#endif
    ++counters.createdPalettes;
    ++counters.livePalettes;
    *out=data;
    return C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_TexturePaletteDestroy(C3D_HTXPAL handle)
{
    REQUIRE(!rendering && counters.livePalettes>0 && handle);
    --counters.livePalettes;
    return C3D_EC_OK;
}
static float firstX, firstY;

static ULONG WINAPI releaseDD(LPDIRECTDRAW d)
{
    REQUIRE(!exclusive && !mode && !initialized && counters.objects==1);
    --counters.objects;
    return 0;
}
static HRESULT WINAPI coop(LPDIRECTDRAW d, HWND window, DWORD flags)
{
    REQUIRE(IsWindow(window) && !IsWindowVisible(window));
    exclusive = flags != DDSCL_NORMAL;
    return DD_OK;
}
static HRESULT WINAPI setMode(LPDIRECTDRAW d, DWORD w, DWORD h, DWORD bpp)
{
    REQUIRE(exclusive && w==MOCK_WIDTH && h==MOCK_HEIGHT && bpp==16);
    mode = 1;
    return DD_OK;
}
static HRESULT WINAPI resetMode(LPDIRECTDRAW d)
{
    REQUIRE(!initialized && mode && counters.objects==1);
    mode = 0;
    return DD_OK;
}
static HRESULT WINAPI surface(LPDIRECTDRAW d, LPDDSURFACEDESC desc, LPDIRECTDRAWSURFACE *out, IUnknown *outer)
{
    REQUIRE(mode && (desc->ddsCaps.dwCaps & DDSCAPS_VIDEOMEMORY));
    if (desc->ddsCaps.dwCaps & DDSCAPS_ZBUFFER) {
        REQUIRE(desc->dwZBufferBitDepth==16 && desc->dwWidth==MOCK_WIDTH && desc->dwHeight==MOCK_HEIGHT);
        *out=&depth;
    } else if ((desc->ddsCaps.dwCaps & DDSCAPS_OFFSCREENPLAIN) && desc->dwWidth==1024) {
        REQUIRE(!rendering && desc->dwHeight<=1280);
        *out=&maps;
    } else if (desc->ddsCaps.dwCaps & DDSCAPS_OFFSCREENPLAIN) {
        REQUIRE(!rendering && desc->dwWidth==512 && desc->dwHeight==512);
        if (counters.failHudPage) { counters.failHudPage=0; return DDERR_OUTOFVIDEOMEMORY; }
        *out=&texture;
    } else {
        REQUIRE(desc->dwBackBufferCount==1);
        *out = &front;
    }
    ++counters.objects;
    return DD_OK;
}
static HRESULT WINAPI attached(LPDIRECTDRAWSURFACE s, LPDDSCAPS caps, LPDIRECTDRAWSURFACE *out)
{
    REQUIRE(s==&front && caps->dwCaps==DDSCAPS_BACKBUFFER);
    *out = &back;
    ++counters.objects;
    return DD_OK;
}
static HRESULT WINAPI attach(LPDIRECTDRAWSURFACE s,LPDIRECTDRAWSURFACE t)
{
    REQUIRE(s==&back && t==&depth && !zAttached);
    zAttached=1;
    return DD_OK;
}
static HRESULT WINAPI detach(LPDIRECTDRAWSURFACE s,DWORD flags,LPDIRECTDRAWSURFACE t)
{
    REQUIRE(s==&back && t==&depth && zAttached);
    zAttached=0;
    return DD_OK;
}
static ULONG WINAPI releaseSurface(LPDIRECTDRAWSURFACE s)
{
    REQUIRE((!initialized || s==&maps) && !locked);
    --counters.objects;
    return 0;
}
static HRESULT WINAPI format(LPDIRECTDRAWSURFACE s, LPDDPIXELFORMAT pf)
{
    pf->dwFlags=DDPF_RGB;
    pf->dwRGBBitCount=16;
    pf->dwRBitMask=0xf800;
    pf->dwGBitMask=0x7e0;
    pf->dwBBitMask=31;
    return DD_OK;
}
static HRESULT WINAPI lost(LPDIRECTDRAWSURFACE s) { return counters.lost ? DDERR_SURFACELOST : DD_OK; }
static HRESULT WINAPI restore(LPDIRECTDRAWSURFACE s)
{
    counters.lost=0;
    ++counters.restores;
    return DD_OK;
}
static HRESULT WINAPI clear(LPDIRECTDRAWSURFACE s, LPRECT r, LPDIRECTDRAWSURFACE src, LPRECT sr, DWORD f, LPDDBLTFX fx)
{
    if (s==&front) {
        REQUIRE(src==&back && !r && !sr && !fx && f==DDBLT_WAIT);
        REQUIRE(!locked && !rendering && !counters.lost && !counters.failDraw);
        ++counters.blitAttempts;
        if (counters.blitFault==BLIT_LOST) { counters.lost=1; return DDERR_SURFACELOST; }
        if (counters.blitFault==BLIT_UNSUPPORTED) return DDERR_UNSUPPORTED;
        if (counters.blitFault==BLIT_NO_HARDWARE) return DDERR_NOBLTHW;
        return DD_OK;
    }
    if (s==&depth) {
        int y;
        REQUIRE(zAttached && (f&DDBLT_DEPTHFILL) && fx->dwFillDepth==65535);
        ++counters.depthAttempts;
        if (counters.depthAttempts==3) {
            /* Test both a rejected clear and a driver reporting false success. */
            return counters.rejectVQ ? DDERR_UNSUPPORTED : DD_OK;
        }
        for (y=0;y<MOCK_HEIGHT;++y) memset(zbuffer+y*Z_STRIDE,255,MOCK_WIDTH*sizeof(WORD));
        return DD_OK;
    }
    if (zAttached) memset(zbuffer,0,sizeof(zbuffer));
    boundZ=0;
    REQUIRE(s==&back && !rendering && !counters.lost && (f&DDBLT_COLORFILL) && fx->dwFillColor==(counters.fixture?0u:0x10a5u));
    state=0;
    return DD_OK;
}
static HRESULT WINAPI lockSurface(LPDIRECTDRAWSURFACE s, LPRECT r, LPDDSURFACEDESC desc, DWORD f, HANDLE e)
{
    REQUIRE(!locked && !rendering && (s==&back || s==&texture || s==&depth || s==&maps));
    locked=1;
    desc->lPitch=2*DRAW_STRIDE;
    desc->lpSurface=pixels;
    if (s==&maps) { desc->lPitch=2048; desc->lpSurface=arena; }
    if (s==&depth) { desc->lPitch=2*Z_STRIDE; desc->lpSurface=zbuffer; }
    if (s==&texture) { desc->lPitch=1024; desc->lpSurface=texels; }
    return DD_OK;
}
static HRESULT WINAPI unlockSurface(LPDIRECTDRAWSURFACE s, LPVOID p)
{
    REQUIRE(locked);
    locked=0;
    return DD_OK;
}
static HRESULT WINAPI flip(LPDIRECTDRAWSURFACE s, LPDIRECTDRAWSURFACE target, DWORD flags)
{
    REQUIRE(s==&front && !rendering && !locked && !counters.failDraw);
    ++counters.flips;
    return DD_OK;
}
HRESULT WINAPI DirectDrawCreate(GUID *g, LPDIRECTDRAW *out, IUnknown *outer)
{
    REQUIRE(!counters.objects);
    dv.Release=releaseDD;
    dv.SetCooperativeLevel=coop;
    dv.SetDisplayMode=setMode;
    dv.RestoreDisplayMode=resetMode;
    dv.CreateSurface=surface;
    sv.Release=releaseSurface;
    sv.GetAttachedSurface=attached;
    sv.AddAttachedSurface=attach;
    sv.DeleteAttachedSurface=detach;
    sv.GetPixelFormat=format;
    sv.IsLost=lost;
    sv.Restore=restore;
    sv.Blt=clear;
    sv.Lock=lockSurface;
    sv.Unlock=unlockSurface;
    sv.Flip=flip;
    *out=&dd;
    ++counters.objects;
    return DD_OK;
}

C3D_EC WINAPI ATI3DCIF_Init(void)
{
    REQUIRE(mode && !initialized && counters.objects==3);
    if (counters.failInit) return (C3D_EC)1;
    initialized=1;
    return C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_Term(void)
{
    REQUIRE(initialized && !context);
    initialized=0;
    return C3D_EC_OK;
}
ATI3DCIF_Term_t ATI3DCIF_Term_lib=ATI3DCIF_Term;
C3D_EC WINAPI ATI3DCIF_GetInfo(PC3D_3DCIFINFO p)
{
    REQUIRE(initialized && p->u32Size==sizeof(*p));
    p->u32TotalRAM=4*1024*1024;
    p->u32CIFCaps1=C3D_CAPS1_SCISSOR|C3D_CAPS1_Z_BUFFER;
#ifdef CIF_MOCK_GLIDE
    p->u32CIFCaps1|=C3D_CAPS1_CI8_TMAP;
    p->u32CIFCaps2=C3D_CAPS2_TEXTURE_CLAMP;
#endif
    return C3D_EC_OK;
}
C3D_HRC WINAPI ATI3DCIF_ContextCreate(void)
{
    REQUIRE(initialized && !context);
    context=1;
    return &context;
}
C3D_EC WINAPI ATI3DCIF_ContextDestroy(C3D_HRC h)
{
    REQUIRE(context && !rendering);
    context=0;
    return C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_ContextSetState(C3D_HRC h, C3D_ERSID id, C3D_PRSDATA data)
{
    REQUIRE(context && !locked);
    REQUIRE(rendering == (state>=6+boundZ*3));
    switch (id) {
    case C3D_ERS_SURF_Z_PTR: {
        int k;
        REQUIRE(*(void **)data==zbuffer && zAttached);
        for (k=0;k<Z_END;++k) {
#ifdef CIF_MOCK_GLIDE
            if (counters.depthBinds==3 && k==MOCK_WIDTH) {
                REQUIRE(zbuffer[k]==1234);
                continue;
            }
#endif
            REQUIRE(zbuffer[k]==65535);
        }
        REQUIRE(zbuffer[Z_END]==0);
        ++counters.depthBinds;
        REQUIRE(counters.depthAttempts==(counters.depthBinds<3 ? counters.depthBinds : 3));
        boundZ=1;
        break;
    }
    case C3D_ERS_SURF_Z_PITCH: REQUIRE(*(int *)data==DRAW_STRIDE); break;
    case C3D_ERS_TMAP_PERSP_COR: REQUIRE(*(int *)data==C3D_ETPC_THREE); break;
    case C3D_ERS_Z_MODE: zState=*(int *)data; REQUIRE(!zState || boundZ); break;
    case C3D_ERS_Z_CMP_FNC:
        compareZ=*(int *)data;
        REQUIRE(compareZ==C3D_EZCMP_EQUAL || compareZ==C3D_EZCMP_LEQUAL || compareZ==C3D_EZCMP_ALWAYS);
        break;
    case C3D_ERS_SURF_DRAW_PTR: REQUIRE(*(void **)data==pixels); break;
    case C3D_ERS_SURF_DRAW_PITCH: REQUIRE(*(int *)data==DRAW_STRIDE); break;
    case C3D_ERS_SURF_DRAW_PF: REQUIRE(*(int *)data==C3D_EPF_RGB565); break;
    case C3D_ERS_SHADE_MODE: REQUIRE(*(int *)data==C3D_ESH_SMOOTH); break;
    case C3D_ERS_PRIM_TYPE: REQUIRE(*(int *)data==C3D_EPRIM_TRI); break;
    case C3D_ERS_VERTEX_TYPE: REQUIRE(*(int *)data==C3D_EV_VTCF); break;
    case C3D_ERS_TMAP_EN: enabled=*(int *)data; REQUIRE(!enabled || selected); break;
    case C3D_ERS_TMAP_SELECT: selected=*(void **)data!=NULL; REQUIRE(!selected || registered); break;
    case C3D_ERS_TMAP_FILTER: REQUIRE(*(int *)data==C3D_ETFILT_MINPNT_MAGPNT || *(int *)data==C3D_ETFILT_MIN2BY2_MAG2BY2); break;
    case C3D_ERS_TMAP_TEXOP: REQUIRE(*(int *)data==C3D_ETEXOP_NONE || (enabled && *(int *)data==C3D_ETEXOP_CHROMAKEY)); break;
    case C3D_ERS_SURF_VPORT: REQUIRE(((C3D_RECT *)data)->right==MOCK_WIDTH); break;
    case C3D_ERS_SURF_SCISSOR: REQUIRE(((C3D_RECT *)data)->bottom==MOCK_HEIGHT); break;
    case C3D_ERS_TMAP_LIGHT: REQUIRE(*(int *)data==C3D_ETL_NONE || *(int *)data==C3D_ETL_MODULATE); break;
    case C3D_ERS_ALPHA_SRC: REQUIRE(*(int *)data==C3D_EASRC_ONE || *(int *)data==C3D_EASRC_DSTCLR || *(int *)data==C3D_EASRC_SRCALPHA); break;
    case C3D_ERS_ALPHA_DST: REQUIRE(*(int *)data==C3D_EADST_ZERO || *(int *)data==C3D_EADST_ONE || *(int *)data==C3D_EADST_INVSRCALPHA); break;
    default: REQUIRE(0);
    }
    ++state;
    return C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_RenderBegin(C3D_HRC h)
{
    REQUIRE(context && !rendering && state==6+3*boundZ);
    rendering=1;
    return C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_RenderPrimList(C3D_VLIST list, C3D_UINT32 n)
{
    unsigned i;
    REQUIRE(rendering && state>=12);
    if (counters.fixture==MOCK_ARCHIVE) {
        REQUIRE(n && n%3==0 && n<=192);
        if (compareZ==C3D_EZCMP_ALWAYS) {
            REQUIRE(n==6 && !enabled && zState==C3D_EZMODE_TESTON_WRITEZ);
            for (i=0;i<n;++i) REQUIRE(((C3D_VTCF *)list[i])->z==65535);
            ++counters.depthQuads;
        }
        for (i=0;i<n;++i) {
            C3D_VTCF *v=(C3D_VTCF *)list[i];
            REQUIRE(v->x>=0 && v->x<=MOCK_WIDTH && v->y>=0 && v->y<=MOCK_HEIGHT);
            REQUIRE(v->z>=0 && v->z<=65535 && v->w>0);
            REQUIRE(_finite(v->s) && _finite(v->t));
        }
        ++counters.draws;
        return C3D_EC_OK;
    }
    if (counters.fixture) {
        REQUIRE(n%6==0 && n<=192);
        for (i=0;i<n;++i) {
            C3D_VTCF *v=(C3D_VTCF *)list[i];
            REQUIRE(v->x>=0 && v->x<=MOCK_WIDTH && v->y>=0 && v->y<=MOCK_HEIGHT);
            REQUIRE(v->s>=0 && v->t>=0 && v->s<=1 && v->t<=1);
        }
        ++counters.draws;
        return C3D_EC_OK;
    }
    REQUIRE(n==3);
    REQUIRE((_controlfp(0,0)&(_MCW_PC|_MCW_RC))==(_PC_53|_RC_NEAR));
    for (i=0;i<n;++i) {
        C3D_VTCF *v=(C3D_VTCF *)list[i];
        REQUIRE(v->x>0 && v->x<MOCK_WIDTH && v->y>0 && v->y<MOCK_HEIGHT && v->a==255 && v->w==1);
        if (i==0) {
            REQUIRE(v->r==255 && v->g==58 && v->b==142);
            if (counters.failDraw) { firstX=v->x; firstY=v->y; }
            else if (!(counters.flips%1000)) REQUIRE(firstX!=v->x || firstY!=v->y);
        }
        if (i==1) REQUIRE(v->r==45 && v->g==237 && v->b==255);
        if (i==2) REQUIRE(v->r==255 && v->g==195 && v->b==50);
    }
    ++counters.draws;
    return counters.failDraw ? (C3D_EC)1 : C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_RenderEnd(void)
{
    REQUIRE(rendering);
    rendering=0;
#ifdef CIF_MOCK_GLIDE
    /* Pass four continues pass three without clearing. The sample in
       DirectDraw padding must survive until the next frame's clear. */
    if (counters.depthBinds==3) zbuffer[MOCK_WIDTH]=1234;
    state=0;
    boundZ=0;
#endif
    ++counters.ends;
    return C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_TextureReg(C3D_PTMAP map,C3D_PHTX out)
{
    if (counters.fixture==MOCK_ARCHIVE && map->apvLevels[0]!=texels) {
        WORD *p=map->apvLevels[0];
        REQUIRE(!rendering && locked && p>=arena && p<arena+1024*1280);
        REQUIRE(map->u32MaxMapXSizeLg2<=10 && map->u32MaxMapYSizeLg2<=10);
        if (map->eTexFormat==C3D_ETF_VQ) {
            REQUIRE(counters.livePalettes && map->htxpalTexPalette && map->apvLevels[10]==p);
            if (counters.rejectVQ) { ++counters.rejectedVQ; return (C3D_EC)1; }
        }
#ifdef CIF_MOCK_GLIDE
        else if (map->eTexFormat==C3D_ETF_CI8) {
            REQUIRE(counters.livePalettes && map->htxpalTexPalette);
            REQUIRE(map->bClampS && !map->bClampT);
            if (counters.rejectVQ) { ++counters.rejectedVQ; return (C3D_EC)1; }
        } else REQUIRE(map->eTexFormat==C3D_ETF_RGB1555 ||
                       map->eTexFormat==C3D_ETF_RGB565 || map->eTexFormat==C3D_ETF_RGB4444);
#else
        else REQUIRE(map->eTexFormat==C3D_ETF_RGB565);
#endif
        *out=p;
        ++registered;
        ++counters.uploads;
        return C3D_EC_OK;
    }
    REQUIRE(!rendering && (counters.fixture==MOCK_ARCHIVE || !registered) && !locked && map->apvLevels[0]==texels);
    REQUIRE(map->u32MaxMapXSizeLg2==9 && map->u32MaxMapYSizeLg2==9);
    REQUIRE(map->eTexFormat==C3D_ETF_RGB565);
    if (counters.fixture!=MOCK_ARCHIVE) REQUIRE(texels[0]==0xf800 && texels[1]==0);
    *out=texels;
    ++registered;
    ++counters.uploads;
    return C3D_EC_OK;
}
C3D_EC WINAPI ATI3DCIF_TextureUnreg(C3D_HTX h)
{
    if (counters.fixture==MOCK_ARCHIVE && h!=texels) {
        REQUIRE(!rendering && registered && !selected && (WORD *)h>=arena && (WORD *)h<arena+1024*1280);
        --registered;
        ++counters.releases;
        return C3D_EC_OK;
    }
    REQUIRE(!rendering && registered && !selected && h==texels);
    --registered;
    ++counters.releases;
    return C3D_EC_OK;
}
