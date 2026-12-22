#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winver.h>
#include <float.h>
#include <ddraw.h>
#include <ati3dcif.h>
#include "cifcore.h"

typedef char check_vertex[sizeof(CIF_Vertex)==40 && sizeof(C3D_VTCF)==40 ? 1 : -1];
typedef HRESULT (WINAPI *CreateDD)(GUID *, LPDIRECTDRAW *, IUnknown *);
typedef struct {
    LPDIRECTDRAWSURFACE surface;
    C3D_HTX handle;
    unsigned revision;
} Resident;
#include "cache.h"
/* The VC6 header predates DirectDraw GammaControl. Query the optional
   primary-surface interface at runtime, keeping the DirectDraw 1 ABI. */
typedef struct RampControl RampControl;
typedef struct {
    HRESULT (WINAPI *QueryInterface)(RampControl *,REFIID,void **);
    ULONG (WINAPI *AddRef)(RampControl *);
    ULONG (WINAPI *Release)(RampControl *);
    HRESULT (WINAPI *GetGammaRamp)(RampControl *,DWORD,void *);
    HRESULT (WINAPI *SetGammaRamp)(RampControl *,DWORD,void *);
} RampVTable;
struct RampControl { const RampVTable *vt; };
struct CIF_Device {
    CIF_Log log;
    CIF_Stats stats;
    HWND window;
    HMODULE drawDLL, atiDLL;
    LPDIRECTDRAW dd;
    LPDIRECTDRAWSURFACE front, back;
    int exclusive, mode, initialized;
    C3D_EPIXFMT format;
    C3D_HRC context;
    ATI3DCIF_Init_t Init;
    ATI3DCIF_Term_t Term;
    ATI3DCIF_GetInfo_t GetInfo;
    ATI3DCIF_ContextCreate_t ContextCreate;
    ATI3DCIF_ContextDestroy_t ContextDestroy;
    ATI3DCIF_ContextSetState_t ContextSetState;
    ATI3DCIF_RenderBegin_t RenderBegin;
    ATI3DCIF_RenderEnd_t RenderEnd;
    ATI3DCIF_RenderPrimList_t RenderPrimList;
    ATI3DCIF_TextureReg_t TextureReg;
    ATI3DCIF_TextureUnreg_t TextureUnreg;
    ATI3DCIF_TexturePaletteCreate_t PaletteCreate;
    ATI3DCIF_TexturePaletteDestroy_t PaletteDestroy;
    int noVQ, noCI;
    CIF_IndexedStats indexed;
    C3D_COLOR fogColor;
    int useFog;
    RampControl *gamma;
    WORD original[3][256];
    int gammaChanged;
    Resident slots[CIF_PAGE_COUNT];
    LPDIRECTDRAWSURFACE z;
    unsigned depthPitch; /* zero until a successful clear and bind */
    int manualZ, blitPresent, ditherOverride;
    CIF_PassProfile *profile;
    LARGE_INTEGER frequency;
    MapCache cache;
};

static CIF_Device singleton;

static void failure(CIF_Device *d, const char *where, DWORD code)
{
    char message[160];
    ++d->stats.errors;
    if (d->stats.errors <= 4 || !(d->stats.errors % 256)) {
        wsprintfA(message, "%s failed (0x%08lX)", where, code);
        d->log(message);
    }
}

static FARPROC resolve(HMODULE dll, const char *name, int bytes)
{
    char key[80];
    FARPROC fn = GetProcAddress(dll, name);
    if (fn) return fn;
    wsprintfA(key, "_%s@%d", name, bytes);
    fn = GetProcAddress(dll, key);
    if (fn) return fn;
    wsprintfA(key, "%s_lib", name);
    fn = GetProcAddress(dll, key);
    return fn ? *(FARPROC *)fn : NULL;
}

static void version(CIF_Device *d)
{
    char path[MAX_PATH];
    DWORD size, ignored;
    UINT length;
    void *data;
    VS_FIXEDFILEINFO *info;
    lstrcpyA(d->stats.version, "unknown");
    if (!GetModuleFileNameA(d->atiDLL, path, sizeof(path))) return;
    size = GetFileVersionInfoSizeA(path, &ignored);
    if (!size) return;
    data = LocalAlloc(LPTR, size);
    if (!data) return;
    if (GetFileVersionInfoA(path, 0, size, data) &&
        VerQueryValueA(data, "\\", (void **)&info, &length) && length >= sizeof(*info))
        wsprintfA(d->stats.version, "%u.%u.%u.%u",
            HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
            HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
    LocalFree(data);
}

int CIF_SetGammaCurve(CIF_Device *d,const unsigned char *curve)
{
    static const GUID iid={0x69c11c3e,0xb46b,0x11d1,{0xad,0x7a,0x00,0xc0,0x4f,0xc2,0x9b,0x4e}};
    WORD adjusted[3][256];
    unsigned channel,i;
    RampControl *iface=NULL;
    if (!d || !d->exclusive || !d->mode || !d->front) return 0;
    if (!curve && !d->gammaChanged) return 1;
    if (!d->gamma) {
        if (!d->front->lpVtbl->QueryInterface ||
            d->front->lpVtbl->QueryInterface(d->front,&iid,(void **)&iface)!=DD_OK || !iface)
            return 0;
        if (iface->vt->GetGammaRamp(iface,0,d->original)!=DD_OK) {
            iface->vt->Release(iface);return 0;
        }
        d->gamma=iface;
    }
    if (curve) for (channel=0;channel<3;channel++)
        for (i=0;i<256;i++) adjusted[channel][i]=d->original[channel][curve[i]];
    if (d->gamma->vt->SetGammaRamp(d->gamma,0,curve ? adjusted : d->original)!=DD_OK) return 0;
    d->gammaChanged=curve!=NULL;
    return 1;
}

void CIF_Close(CIF_Device *d)
{
    int i;
    if (!d) return;
    if (d->gamma) {
        CIF_SetGammaCurve(d,NULL);
        d->gamma->vt->Release(d->gamma);
    }
    if (d->context) d->ContextDestroy(d->context);
    CIF_FreeTextures(d);
    for (i=0;i<CIF_PAGE_COUNT;i++)
        if (d->slots[i].handle) d->TextureUnreg(d->slots[i].handle);
    if (d->initialized) d->Term();
    if (d->z) {
        d->back->lpVtbl->DeleteAttachedSurface(d->back,0,d->z);
        d->z->lpVtbl->Release(d->z);
    }
    for (i=0;i<CIF_PAGE_COUNT;i++)
        if (d->slots[i].surface) d->slots[i].surface->lpVtbl->Release(d->slots[i].surface);
    if (d->back) d->back->lpVtbl->Release(d->back);
    if (d->front) d->front->lpVtbl->Release(d->front);
    if (d->mode) d->dd->lpVtbl->RestoreDisplayMode(d->dd);
    if (d->exclusive) d->dd->lpVtbl->SetCooperativeLevel(d->dd, d->window, DDSCL_NORMAL);
    if (d->dd) d->dd->lpVtbl->Release(d->dd);
    if (d->atiDLL) FreeLibrary(d->atiDLL);
    if (d->drawDLL) FreeLibrary(d->drawDLL);
    ZeroMemory(d, sizeof(*d));
}

#ifndef CIF_TEST_DRIVERS
#define DRAW_DRIVER "ddraw.dll"
#define ATI_DRIVER "ati3dcif.dll"
#else
#define DRAW_DRIVER "mockdrivers.dll"
#define ATI_DRIVER "mockdrivers.dll"
#endif

#define LOAD(name,n) if (!(d->name = (ATI3DCIF_##name##_t)resolve(d->atiDLL, "ATI3DCIF_" #name, n))) { failure(d, #name, ERROR_PROC_NOT_FOUND); goto fail; }
#define CHECK(label,call) if ((result = (call)) != 0) { failure(d, label, result); goto fail; }

CIF_Device *CIF_Open(void *window, unsigned width, unsigned height, CIF_Log log)
{
    CIF_Device *d = &singleton;
    DDSURFACEDESC desc;
    DDSCAPS caps;
    DDPIXELFORMAT pf;
    C3D_3DCIFINFO info;
    CreateDD create;
    LONG result;
    if (!window || !log || d->window || !width || !height || width>2048 || height>4096) return NULL;
    d->window = (HWND)window;
    d->log = log;
    d->stats.width = width;
    d->stats.height = height;
    d->atiDLL = LoadLibraryA(ATI_DRIVER);
    if (!d->atiDLL) { failure(d, ATI_DRIVER, GetLastError()); goto fail; }
    LOAD(Init,0)
    LOAD(Term,0)
    LOAD(GetInfo,4)
    LOAD(ContextCreate,0)
    LOAD(ContextDestroy,4)
    LOAD(ContextSetState,12)
    LOAD(RenderBegin,4)
    LOAD(RenderEnd,0)
    LOAD(RenderPrimList,8)
    LOAD(TextureReg,8)
    LOAD(TextureUnreg,4)
    d->PaletteCreate=(ATI3DCIF_TexturePaletteCreate_t)resolve(d->atiDLL,"ATI3DCIF_TexturePaletteCreate",12);
    d->PaletteDestroy=(ATI3DCIF_TexturePaletteDestroy_t)resolve(d->atiDLL,"ATI3DCIF_TexturePaletteDestroy",4);
    d->noVQ=!d->PaletteCreate || !d->PaletteDestroy;
    d->noCI=d->noVQ;
    version(d);
    d->drawDLL = LoadLibraryA(DRAW_DRIVER);
    if (!d->drawDLL) { failure(d, DRAW_DRIVER, GetLastError()); goto fail; }
    create = (CreateDD)GetProcAddress(d->drawDLL, "DirectDrawCreate");
    if (!create) { failure(d, "DirectDrawCreate", GetLastError()); goto fail; }
    CHECK("DirectDrawCreate", create(NULL, &d->dd, NULL))
    CHECK("exclusive", d->dd->lpVtbl->SetCooperativeLevel(d->dd, d->window, DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE))
    d->exclusive = 1;
    CHECK("mode", d->dd->lpVtbl->SetDisplayMode(d->dd, width, height, 16))
    d->mode = 1;
    ZeroMemory(&desc, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    desc.dwBackBufferCount = 1;
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_COMPLEX | DDSCAPS_FLIP | DDSCAPS_VIDEOMEMORY;
    CHECK("flip chain", d->dd->lpVtbl->CreateSurface(d->dd, &desc, &d->front, NULL))
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    CHECK("back buffer", d->front->lpVtbl->GetAttachedSurface(d->front, &caps, &d->back))
    ZeroMemory(&pf, sizeof(pf));
    pf.dwSize = sizeof(pf);
    CHECK("pixel format", d->back->lpVtbl->GetPixelFormat(d->back, &pf))
    if (!(pf.dwFlags & DDPF_RGB) || pf.dwRGBBitCount != 16 || pf.dwBBitMask != 31 ||
        !((pf.dwRBitMask==0xf800 && pf.dwGBitMask==0x7e0) ||
          (pf.dwRBitMask==0x7c00 && pf.dwGBitMask==0x3e0))) {
        failure(d, "unsupported display format", pf.dwRBitMask);
        goto fail;
    }
    d->format = pf.dwRBitMask==0xf800 ? C3D_EPF_RGB565 : C3D_EPF_RGB1555;
    /* The driver inspects the active mode during Init. */
    CHECK("ATI3DCIF_Init", d->Init())
    d->initialized = 1;
    ZeroMemory(&info, sizeof(info));
    info.u32Size = sizeof(info);
    CHECK("GetInfo", d->GetInfo(&info))
    d->stats.caps1 = info.u32CIFCaps1;
    if (!(d->stats.caps1 & C3D_CAPS1_CI8_TMAP)) d->noCI=1;
    d->stats.caps2 = info.u32CIFCaps2;
    d->stats.ram = info.u32TotalRAM;
    d->stats.asic = info.u32ASICID;
    d->stats.revision = info.u32ASICRevision;
    d->context = d->ContextCreate();
    if (!d->context) { failure(d, "ContextCreate", 0); goto fail; }
    return d;
fail:
    CIF_Close(d);
    return NULL;
}

const CIF_Stats *CIF_GetStats(const CIF_Device *d)
{
    return &d->stats;
}

void CIF_SetPassProfile(CIF_Device *d,CIF_PassProfile *record)
{
    if(!d)return;
    d->profile=record;
    if(record && !QueryPerformanceFrequency(&d->frequency))d->frequency.QuadPart=0;
}

static unsigned stageTime(CIF_Device *d,LARGE_INTEGER *last)
{
    LARGE_INTEGER now;
    unsigned us;
    if(!d->frequency.QuadPart || !QueryPerformanceCounter(&now))return 0;
    us=(unsigned)((now.QuadPart-last->QuadPart)*1000000/d->frequency.QuadPart);
    *last=now;
    return us;
}

#define STATE(id,value) { if(d->profile)++d->profile->states; CHECK(#id, d->ContextSetState(d->context, C3D_ERS_##id, &(value))) }
const CIF_IndexedStats *CIF_GetIndexedStats(const CIF_Device *d)
{
    return d ? &d->indexed : NULL;
}

#include "cache.inc"
#include "depth.inc"
int CIF_Present(CIF_Device *d, unsigned rgb, const CIF_Vertex *v, unsigned count)
{
    return CIF_PresentCapture(d, rgb, v, count, NULL, NULL);
}

/* A registration refers to VRAM directly. Never change or release it inside
   RenderBegin/RenderEnd. The CPU page survives surface loss. */
static int upload(CIF_Device *d, Resident *slot, const CIF_Page *page)
{
    DDSURFACEDESC desc;
    C3D_TMAP map;
    LONG result;
    unsigned i;
    WORD *dst;
    int lost = slot->surface && slot->surface->lpVtbl->IsLost(slot->surface)==DDERR_SURFACELOST;
    if (!lost && slot->handle && slot->revision==page->revision) return 1;
    if (slot->handle) {
        CHECK("TextureUnreg", d->TextureUnreg(slot->handle))
        slot->handle = NULL;
    }
    if (lost) {
        CHECK("texture restore", slot->surface->lpVtbl->Restore(slot->surface))
    }
    if (!slot->surface) {
        ZeroMemory(&desc,sizeof(desc));
        desc.dwSize=sizeof(desc);
        desc.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT;
        desc.dwWidth=desc.dwHeight=CIF_PAGE_SIZE;
        desc.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY;
        result=d->dd->lpVtbl->CreateSurface(d->dd,&desc,&slot->surface,NULL);
        if (result && d->cache.surface) {
            /* A new HUD page may no longer fit beside the current arena.
               All level textures have CPU backing. Rebuild the arena in
               the remaining video memory before starting this frame. */
            CIF_FreeTextures(d);
            result=d->dd->lpVtbl->CreateSurface(d->dd,&desc,&slot->surface,NULL);
        }
        if (result || !slot->surface) { failure(d,"texture surface",result); return 0; }
    }
    ZeroMemory(&desc,sizeof(desc));
    desc.dwSize=sizeof(desc);
    CHECK("texture lock",slot->surface->lpVtbl->Lock(slot->surface,NULL,&desc,DDLOCK_WAIT,NULL))
    dst=(WORD *)desc.lpSurface;
    if (!dst || desc.lPitch<CIF_PAGE_SIZE*2) {
        slot->surface->lpVtbl->Unlock(slot->surface,NULL);
        failure(d,"texture pitch",desc.lPitch);
        return 0;
    }
    /* CIF takes a contiguous map with no pitch argument. */
    if (d->format==C3D_EPF_RGB1555)
        CopyMemory(dst,page->texels,CIF_PAGE_SIZE*CIF_PAGE_SIZE*2);
    else for (i=0;i<CIF_PAGE_SIZE*CIF_PAGE_SIZE;++i) {
        WORD c=page->texels[i];
        WORD rgb=(WORD)(((c&0x7fe0)<<1)|(c&31)|((c>>4)&32));
        dst[i]=(c&0x8000) ? (rgb ? rgb : 1) : 0;
    }
    CHECK("texture unlock",slot->surface->lpVtbl->Unlock(slot->surface,NULL))
    ZeroMemory(&map,sizeof(map));
    map.u32Size=sizeof(map);
    map.apvLevels[0]=dst;
    map.u32MaxMapXSizeLg2=map.u32MaxMapYSizeLg2=9;
    map.eTexFormat=d->format==C3D_EPF_RGB1555 ? C3D_ETF_RGB1555 : C3D_ETF_RGB565;
    CHECK("TextureReg",d->TextureReg(&map,&slot->handle))
    if (!slot->handle) { failure(d,"texture handle",0); return 0; }
    slot->revision=page->revision;
    ++d->stats.uploads;
    return 1;
fail:
    return 0;
}

void CIF_SetBlitPresent(CIF_Device *d, int enabled)
{
    if (!d || !d->context) return;
    d->blitPresent=enabled!=0;
    d->log(d->blitPresent ? "present: Blt" : "present: Flip");
}

void CIF_SetDither(CIF_Device *d,int enabled)
{
    if (d) d->ditherOverride=enabled<0 ? 0 : enabled ? 1 : -1;
}

int CIF_SetFogColor(CIF_Device *d,unsigned rgb)
{
    if (!d || !(d->stats.caps1&C3D_CAPS1_FOG)) return 0;
    d->fogColor.r=rgb>>16;d->fogColor.g=rgb>>8;d->fogColor.b=rgb;d->fogColor.a=0;
    d->useFog=1;
    return 1;
}

static HRESULT display(CIF_Device *d)
{
    if (d->blitPresent) {
        HRESULT hr=d->front->lpVtbl->Blt(d->front,NULL,d->back,NULL,DDBLT_WAIT,NULL);
        /* A lost surface must be restored and redrawn on the next frame. */
        if (hr!=DDERR_UNSUPPORTED && hr!=DDERR_NOBLTHW) return hr;
        d->blitPresent=0;
        d->log("present: Blt unsupported, reverting to Flip");
    }
    return d->front->lpVtbl->Flip(d->front,NULL,DDFLIP_WAIT);
}

int CIF_Transfer565(CIF_Device *d,int back,int write,unsigned x,unsigned y,
                    unsigned width,unsigned height,void *pixels,int pitch)
{
    DDSURFACEDESC desc;
    LPDIRECTDRAWSURFACE surface;
    LONG result;
    unsigned row,col;
    if (!d || !d->context || !pixels || !width || !height ||
        width>d->stats.width || height>d->stats.height ||
        x>d->stats.width-width || y>d->stats.height-height ||
        (pitch&1) || (pitch>-(int)(width*2) && pitch<(int)(width*2)) ||
        pitch>0x7fffffff/(int)height || pitch<-(0x7fffffff/(int)height)) return 0;
    surface=back ? d->back : d->front;
    ZeroMemory(&desc,sizeof(desc));
    desc.dwSize=sizeof(desc);
    CHECK("region lock",surface->lpVtbl->Lock(surface,NULL,&desc,DDLOCK_WAIT,NULL))
    if (!desc.lpSurface || desc.lPitch<(LONG)d->stats.width*2) {
        surface->lpVtbl->Unlock(surface,NULL);
        failure(d,"region address/pitch",desc.lPitch);
        return 0;
    }
    for (row=0;row<height;row++) {
        WORD *device=(WORD *)((BYTE *)desc.lpSurface+(y+row)*desc.lPitch)+x;
        WORD *cpu=(WORD *)((BYTE *)pixels+(int)row*pitch);
        if (d->format==C3D_EPF_RGB565) {
            if (write) CopyMemory(device,cpu,width*2);
            else CopyMemory(cpu,device,width*2);
        } else if (write) {
            for (col=0;col<width;col++)
                device[col]=(WORD)(((cpu[col]>>1)&0x7fe0)|(cpu[col]&31));
        } else {
            for (col=0;col<width;col++) {
                WORD v=device[col];
                cpu[col]=(WORD)(((v&0x7fe0)<<1)|((v>>4)&32)|(v&31));
            }
        }
    }
    CHECK("region unlock",surface->lpVtbl->Unlock(surface,NULL))
    return 1;
fail:
    return 0;
}

/* Move only whole batches with the same state and texture. Each
   intervening batch must miss the candidate by at least a pixel on one
   axis. The guard includes subpixel setup rounding on the Rage Pro. */
static int disjoint(const CIF_Batch *candidate,const CIF_Batch *first,unsigned span,unsigned skip)
{
    const CIF_Vertex *v=candidate->vertices;
    float l=v->x,r=l,t=v->y,b=t;
    unsigned i,j;
    for(i=1;i<candidate->count;i++){
        if(v[i].x<l)l=v[i].x;
        if(v[i].x>r)r=v[i].x;
        if(v[i].y<t)t=v[i].y;
        if(v[i].y>b)b=v[i].y;
    }
    l-=1;r+=1;t-=1;b+=1;
    for(j=1;j<span;j++){
        unsigned outside=15;
        if(skip&(1u<<j))continue;
        v=first[j].vertices;
        for(i=0;i<first[j].count;i++){
            outside&=(v[i].x<l)|((v[i].x>r)<<1)|((v[i].y<t)<<2)|((v[i].y>b)<<3);
            if(!outside)return 0;
        }
    }
    return 1;
}

static int submit(CIF_Device *d, unsigned rgb, const CIF_Page *pages, const CIF_Batch *batches, unsigned total,
                       unsigned short *pixels, int *is565, unsigned actions)
{
    LPDIRECTDRAWSURFACE surface;
    DDSURFACEDESC desc;
    DDBLTFX fx;
    C3D_RECT viewport;
    C3D_EVERTEX vertex = C3D_EV_VTCF;
    C3D_EPRIM prim = C3D_EPRIM_TRI;
    C3D_ESHADE shade = C3D_ESH_SMOOTH;
    C3D_EASRC src = C3D_EASRC_ONE;
    C3D_EADST dst = C3D_EADST_ZERO;
    C3D_ETLIGHT light = C3D_ETL_NONE;
    C3D_BOOL off = 0;
    C3D_PVOID list[192];
    unsigned i, n, b, mask=0, flags=0, previous=~0u;
    int textured=0, depth=0, blend=-1, texop=-1;
    C3D_EZMODE zmode;
    C3D_EZCMP cmp;
    C3D_ETPERSPCOR perspective=C3D_ETPC_THREE;
    C3D_HTX handle = NULL;
    C3D_BOOL enabled = 0;
    C3D_BOOL fog=0;
    C3D_ETEXFILTER filter = C3D_ETFILT_MINPNT_MAGPNT;
    C3D_ETEXOP op;
    LONG result, end;
    CIF_PassProfile *profile;
    LARGE_INTEGER mark={0};
    unsigned skip=0;
#define MARK(field) if(profile)profile->field=stageTime(d,&mark);
    if (!d || !d->context || (total && !batches)) return 0;
    profile=d->profile;
    if(profile){ZeroMemory(profile,sizeof(*profile));QueryPerformanceCounter(&mark);}
    surface=(actions&CIF_FRONT) ? d->front : d->back;
    if (actions&CIF_CLEAR_DEPTH) depth=1;
    if (d->front->lpVtbl->IsLost(d->front)==DDERR_SURFACELOST) {
        CHECK("restore", d->front->lpVtbl->Restore(d->front))
        d->depthPitch=0;
        ++d->stats.restores;
        if (!flushMaps(d)) return 0;
        for (i=0;i<CIF_PAGE_COUNT;++i) d->slots[i].revision=0;
    }
    for (b=0;b<total;++b) {
        if (batches[b].flags&CIF_DEPTH) depth=1;
        if (batches[b].texture || batches[b].page>=0) textured=1;
    }
    /* A readback or CPU transfer may already have flushed the draw pass. */
    if(!total && !pixels && (actions&(CIF_CLEAR_COLOR|CIF_CLEAR_DEPTH|CIF_FLIP))==CIF_FLIP){
        MARK(prepare)
        CHECK("present", display(d))
        MARK(present)
        ++d->stats.frames;
        d->stats.vqUsed=d->stats.visibleBytes=0;
        return 1;
    }
    if (depth && !makeDepth(d)) return 0;
    for (b=0;b<total;++b) {
        int p=batches[b].page;
        if (p>=0 && batches[b].texture) return 0;
        if (!batches[b].vertices || !batches[b].count || batches[b].count%3 ||
            p < -1 || p>=CIF_PAGE_COUNT) return 0;
        if (p>=0 && !(mask & (1u<<p))) {
            if (!pages || !pages[p].texels || !pages[p].revision ||
                !upload(d,&d->slots[p],&pages[p])) return 0;
            mask |= 1u<<p;
        }
    }
    if (!prepareMaps(d,batches,total)) return 0;
    ZeroMemory(&fx, sizeof(fx));
    fx.dwSize = sizeof(fx);
    fx.dwFillColor = (rgb & 255) >> 3;
    if (d->format == C3D_EPF_RGB565)
        fx.dwFillColor |= ((rgb>>8)&0xf800) | ((rgb>>5)&0x7e0);
    else
        fx.dwFillColor |= ((rgb>>9)&0x7c00) | ((rgb>>6)&0x3e0);
    MARK(prepare)
    if (actions&CIF_CLEAR_COLOR) {
        CHECK("clear", surface->lpVtbl->Blt(surface, NULL, NULL, NULL, DDBLT_COLORFILL|DDBLT_WAIT, &fx))
    }
    ZeroMemory(&desc, sizeof(desc));
    desc.dwSize = sizeof(desc);
    MARK(clear)
    CHECK("lock", surface->lpVtbl->Lock(surface, NULL, &desc, DDLOCK_WAIT, NULL))
    CHECK("unlock", surface->lpVtbl->Unlock(surface, NULL))
    if (!desc.lpSurface || desc.lPitch < (LONG)d->stats.width*2 || (desc.lPitch & 15)) {
        failure(d, "draw pitch/address", desc.lPitch);
        return 0;
    }
    MARK(lock)
    d->stats.pitch = desc.lPitch/2;
    viewport.left = viewport.top = 0;
    viewport.right = d->stats.width;
    viewport.bottom = d->stats.height;
    STATE(SURF_DRAW_PTR, desc.lpSurface)
    STATE(SURF_DRAW_PITCH, d->stats.pitch)
    STATE(SURF_DRAW_PF, d->format)
    if (depth && !bindDepth(d,(actions&CIF_CLEAR_DEPTH)!=0)) return 0;
    if (depth) { STATE(TMAP_PERSP_COR,perspective) }
    STATE(SURF_VPORT, viewport)
    STATE(VERTEX_TYPE, vertex)
    if (d->stats.caps1 & C3D_CAPS1_SCISSOR) {
        STATE(SURF_SCISSOR, viewport)
    }
    if (d->stats.caps1 & C3D_CAPS1_DITHER_EN) {
        C3D_BOOL dither = d->ditherOverride ? d->ditherOverride>0 : !textured;
        STATE(DITHER_EN, dither)
    }
    if (d->useFog) {
        STATE(FG_CLR, d->fogColor)
        STATE(FOG_EN, fog)
    }
    CHECK("RenderBegin", d->RenderBegin(d->context))
    MARK(setup)
#define DRAW_STATE(id,value) if(profile)++profile->states; if ((result = d->ContextSetState(d->context,C3D_ERS_##id,&(value))) != 0) { failure(d,#id,result); d->RenderEnd(); return 0; }
    DRAW_STATE(PRIM_TYPE, prim)
    DRAW_STATE(SHADE_MODE, shade)
    DRAW_STATE(TMAP_EN, off)
    DRAW_STATE(TMAP_LIGHT, light)
    DRAW_STATE(ALPHA_SRC, src)
    DRAW_STATE(ALPHA_DST, dst)
    result=0;
    for (b=0;b<total;++b,skip>>=1) {
        const CIF_Batch *batch=&batches[b];
        const CIF_Vertex *v=batch->vertices;
        unsigned count=batch->count;
        int p=batch->page;
        unsigned changed;
        if(skip&1)continue;
        flags=batch->flags;
        changed=b ? flags^previous : ~0u;
        if (fog && !(flags&CIF_FOG)) {
            fog=0;
            DRAW_STATE(FOG_EN,fog)
        }
        if (textured) {
            C3D_HTX next=batch->texture ? d->cache.slots[batch->texture->id].handle :
                         p>=0 ? d->slots[p].handle : NULL;
            C3D_BOOL on=next!=NULL;
            if (handle!=next) {
                if(profile)++profile->switches;
                handle=next;
                DRAW_STATE(TMAP_SELECT,handle)
            }
            if (enabled!=on) {
                enabled=on;
                DRAW_STATE(TMAP_EN,enabled)
            }
            if (changed&CIF_LINEAR) {
                filter=(flags&CIF_LINEAR) ? C3D_ETFILT_MIN2BY2_MAG2BY2 : C3D_ETFILT_MINPNT_MAGPNT;
                DRAW_STATE(TMAP_FILTER,filter)
            }
            if ((changed&(CIF_MASKED|CIF_TEX_ALPHA|CIF_ZERO_KEY)) || (flags&CIF_MASKED)) {
                op=(flags&CIF_ZERO_KEY) ? C3D_ETEXOP_CHROMAKEY :
                    (flags&CIF_TEX_ALPHA) ? C3D_ETEXOP_ALPHA : !(flags&CIF_MASKED) ? C3D_ETEXOP_NONE :
                    ((flags&CIF_MAP_1555) ||
                     ((flags&CIF_MAP_CI8) && !d->cache.slots[batch->texture->id].palette) ||
                     (d->format==C3D_EPF_RGB1555 &&
                     !(flags&CIF_MAP_565) && (!batch->texture || !d->cache.slots[batch->texture->id].palette)) ?
                        C3D_ETEXOP_ALPHA_MASK : C3D_ETEXOP_CHROMAKEY);
                if (texop!=(int)op) {
                    DRAW_STATE(TMAP_TEXOP,op)
                    texop=(int)op;
                }
            }
            if (changed&CIF_MODULATE) {
                light=(flags&CIF_MODULATE) ? C3D_ETL_MODULATE : C3D_ETL_NONE;
                DRAW_STATE(TMAP_LIGHT,light)
            }
        }
        if (d->z && (changed&(CIF_DEPTH|CIF_WRITE_DEPTH|CIF_EQUAL|CIF_DEPTH_ALWAYS))) {
            zmode=!(flags&CIF_DEPTH) ? C3D_EZMODE_OFF :
                (flags&CIF_WRITE_DEPTH) ? C3D_EZMODE_TESTON_WRITEZ : C3D_EZMODE_TESTON;
            cmp=(flags&CIF_DEPTH_ALWAYS) ? C3D_EZCMP_ALWAYS :
                (flags&CIF_EQUAL) ? C3D_EZCMP_EQUAL : C3D_EZCMP_LEQUAL;
            if(changed&(CIF_EQUAL|CIF_DEPTH_ALWAYS)){ DRAW_STATE(Z_CMP_FNC,cmp) }
            if(changed&(CIF_DEPTH|CIF_WRITE_DEPTH)){ DRAW_STATE(Z_MODE,zmode) }
        }
        if (blend!=batch->blend && (blend>0 || batch->blend)) {
            C3D_EASRC oldSrc=src;
            C3D_EADST oldDst=dst;
            src=(batch->blend==CIF_ALPHA || batch->blend==CIF_ALPHA_ADD) ? C3D_EASRC_SRCALPHA :
                batch->blend==CIF_MULTIPLY ? C3D_EASRC_DSTCLR : C3D_EASRC_ONE;
            dst=batch->blend==CIF_ALPHA ? C3D_EADST_INVSRCALPHA :
                (batch->blend==CIF_ADD || batch->blend==CIF_ALPHA_ADD) ? C3D_EADST_ONE : C3D_EADST_ZERO;
            if(src!=oldSrc){ DRAW_STATE(ALPHA_SRC, src) }
            if(dst!=oldDst){ DRAW_STATE(ALPHA_DST, dst) }
        }
        blend=batch->blend;
        if (d->useFog && !fog && (flags&CIF_FOG)) {
            fog=1;
            DRAW_STATE(FOG_EN,fog)
        }
        previous=flags;
        while (count) {
            n = count > 192 ? 192 : count;
            for (i=0; i<n; ++i) list[i] = (void *)&v[i];
            v+=n;count-=n;
            if(!count && (actions&CIF_COALESCE) && batch->texture && !batch->blend &&
               (flags&(CIF_DEPTH|CIF_WRITE_DEPTH|CIF_DEPTH_ALWAYS))==(CIF_DEPTH|CIF_WRITE_DEPTH)){
                unsigned j;
                for(j=1;j<=6 && b+j<total;j++){
                    const CIF_Batch *other=batch+j;
                    if(skip&(1u<<j))continue;
                    if(other->blend || !other->texture || other->flags!=flags)break;
                    if(other->texture!=batch->texture)continue;
                    if(other->count>192-n || !disjoint(other,batch,j,skip))break;
                    for(i=0;i<other->count;i++)list[n++]=(void*)&other->vertices[i];
                    skip|=1u<<j;
                    if(profile)++profile->merged;
                }
            }
            result = d->RenderPrimList(list, n);
            if (result) break;
            ++d->stats.batches;
            if(profile)++profile->lists;
        }
        if (result) break;
    }
    if (fog) {
        LONG drawResult=result;
        DRAW_STATE(FOG_EN,off)
        result=drawResult;
    }
    if (textured) {
        LONG drawResult=result;
        handle=NULL;
        DRAW_STATE(TMAP_SELECT, handle)
        DRAW_STATE(TMAP_EN, off)
        result=drawResult;
    }
#undef DRAW_STATE
    MARK(draw)
    end = d->RenderEnd();
    if (result) failure(d, "RenderPrimList", result);
    if (end) failure(d, "RenderEnd", end);
    if (result || end) return 0;
    if (pixels) {
        ZeroMemory(&desc, sizeof(desc));
        desc.dwSize = sizeof(desc);
        CHECK("capture lock", surface->lpVtbl->Lock(surface, NULL, &desc, DDLOCK_WAIT, NULL))
        if (!desc.lpSurface || desc.lPitch < (LONG)d->stats.width*2) {
            surface->lpVtbl->Unlock(surface, NULL);
            failure(d, "capture address/pitch", desc.lPitch);
            return 0;
        }
        for (i=0; i<d->stats.height; ++i)
            CopyMemory(pixels+i*d->stats.width, (BYTE *)desc.lpSurface+i*desc.lPitch, d->stats.width*2);
        CHECK("capture unlock", surface->lpVtbl->Unlock(surface, NULL))
        if (is565) *is565 = d->format==C3D_EPF_RGB565;
    }
    MARK(end)
    if (actions&CIF_FLIP) {
        CHECK("present", display(d))
        MARK(present)
        ++d->stats.frames;
    }
    return 1;
fail:
    return 0;
}

int CIF_PresentCapture(CIF_Device *d, unsigned rgb, const CIF_Vertex *v, unsigned count,
                       unsigned short *pixels, int *is565)
{
    CIF_Batch batch;
    batch.vertices=v;
    batch.count=count;
    batch.page=-1;
    batch.blend=0;
    batch.flags=0;
    batch.texture=NULL;
    return CIF_PresentBatches(d,rgb,NULL,&batch,1,pixels,is565);
}

int CIF_PresentBatches(CIF_Device *d, unsigned rgb, const CIF_Page *pages, const CIF_Batch *batches,
                       unsigned total, unsigned short *pixels, int *is565)
{
    unsigned i,actions=CIF_CLEAR_COLOR|CIF_FLIP;
    if (batches) for (i=0;i<total;i++) if (batches[i].flags&CIF_DEPTH) {
        actions|=CIF_CLEAR_DEPTH;
        break;
    }
    return CIF_SubmitBatches(d,rgb,pages,batches,total,pixels,is565,actions);
}

int CIF_SubmitBatches(CIF_Device *d, unsigned rgb, const CIF_Page *pages, const CIF_Batch *batches,
                      unsigned total, unsigned short *pixels, int *is565,unsigned actions)
{
    unsigned previous = _controlfp(0, 0);
    int ok;
    _controlfp(_PC_53 | _RC_NEAR, _MCW_PC | _MCW_RC);
    ok = submit(d, rgb, pages, batches, total, pixels, is565,actions);
    _controlfp(previous, _MCW_PC | _MCW_RC);
    return ok;
}
