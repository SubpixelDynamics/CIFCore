#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winver.h>
#include <float.h>
#include <ddraw.h>
#include <ati3dcif.h>
#include "cifcore.h"

typedef char check_vertex[sizeof(CIF_Vertex)==40 && sizeof(C3D_VTCF)==40 ? 1 : -1];
typedef HRESULT (WINAPI *CreateDD)(GUID *, LPDIRECTDRAW *, IUnknown *);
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

void CIF_Close(CIF_Device *d)
{
    if (!d) return;
    if (d->context) d->ContextDestroy(d->context);
    if (d->initialized) d->Term();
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

#define STATE(id,value) CHECK(#id, d->ContextSetState(d->context, C3D_ERS_##id, &(value)))
int CIF_Present(CIF_Device *d, unsigned rgb, const CIF_Vertex *v, unsigned count)
{
    return CIF_PresentCapture(d, rgb, v, count, NULL, NULL);
}

static int submit(CIF_Device *d, unsigned rgb, const CIF_Vertex *v, unsigned count,
                       unsigned short *pixels, int *is565)
{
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
    unsigned i, n;
    LONG result, end;
    if (!d || !d->context || !v || !count || count%3) return 0;
    if (d->front->lpVtbl->IsLost(d->front)==DDERR_SURFACELOST) {
        CHECK("restore", d->front->lpVtbl->Restore(d->front))
        ++d->stats.restores;
    }
    ZeroMemory(&fx, sizeof(fx));
    fx.dwSize = sizeof(fx);
    fx.dwFillColor = (rgb & 255) >> 3;
    if (d->format == C3D_EPF_RGB565)
        fx.dwFillColor |= ((rgb>>8)&0xf800) | ((rgb>>5)&0x7e0);
    else
        fx.dwFillColor |= ((rgb>>9)&0x7c00) | ((rgb>>6)&0x3e0);
    CHECK("clear", d->back->lpVtbl->Blt(d->back, NULL, NULL, NULL, DDBLT_COLORFILL|DDBLT_WAIT, &fx))
    ZeroMemory(&desc, sizeof(desc));
    desc.dwSize = sizeof(desc);
    CHECK("lock", d->back->lpVtbl->Lock(d->back, NULL, &desc, DDLOCK_WAIT, NULL))
    CHECK("unlock", d->back->lpVtbl->Unlock(d->back, NULL))
    if (!desc.lpSurface || desc.lPitch < (LONG)d->stats.width*2 || (desc.lPitch & 15)) {
        failure(d, "draw pitch/address", desc.lPitch);
        return 0;
    }
    d->stats.pitch = desc.lPitch/2;
    viewport.left = viewport.top = 0;
    viewport.right = d->stats.width;
    viewport.bottom = d->stats.height;
    STATE(SURF_DRAW_PTR, desc.lpSurface)
    STATE(SURF_DRAW_PITCH, d->stats.pitch)
    STATE(SURF_DRAW_PF, d->format)
    STATE(SURF_VPORT, viewport)
    STATE(VERTEX_TYPE, vertex)
    if (d->stats.caps1 & C3D_CAPS1_SCISSOR) {
        STATE(SURF_SCISSOR, viewport)
    }
    CHECK("RenderBegin", d->RenderBegin(d->context))
#define DRAW_STATE(id,value) if ((result = d->ContextSetState(d->context,C3D_ERS_##id,&(value))) != 0) { failure(d,#id,result); d->RenderEnd(); return 0; }
    DRAW_STATE(PRIM_TYPE, prim)
    DRAW_STATE(SHADE_MODE, shade)
    DRAW_STATE(TMAP_EN, off)
    DRAW_STATE(TMAP_LIGHT, light)
    DRAW_STATE(ALPHA_SRC, src)
    DRAW_STATE(ALPHA_DST, dst)
#undef DRAW_STATE
    while (count) {
        n = count > 192 ? 192 : count;
        for (i=0; i<n; ++i) list[i] = (void *)&v[i];
        result = d->RenderPrimList(list, n);
        if (result) break;
        v += n;
        count -= n;
    }
    end = d->RenderEnd();
    if (result) failure(d, "RenderPrimList", result);
    if (end) failure(d, "RenderEnd", end);
    if (result || end) return 0;
    if (pixels) {
        ZeroMemory(&desc, sizeof(desc));
        desc.dwSize = sizeof(desc);
        CHECK("capture lock", d->back->lpVtbl->Lock(d->back, NULL, &desc, DDLOCK_WAIT, NULL))
        if (!desc.lpSurface || desc.lPitch < (LONG)d->stats.width*2) {
            d->back->lpVtbl->Unlock(d->back, NULL);
            failure(d, "capture address/pitch", desc.lPitch);
            return 0;
        }
        for (i=0; i<d->stats.height; ++i)
            CopyMemory(pixels+i*d->stats.width, (BYTE *)desc.lpSurface+i*desc.lPitch, d->stats.width*2);
        CHECK("capture unlock", d->back->lpVtbl->Unlock(d->back, NULL))
        if (is565) *is565 = d->format==C3D_EPF_RGB565;
    }
    CHECK("flip", d->front->lpVtbl->Flip(d->front, NULL, DDFLIP_WAIT))
    ++d->stats.frames;
    return 1;
fail:
    return 0;
}

int CIF_PresentCapture(CIF_Device *d, unsigned rgb, const CIF_Vertex *v, unsigned count,
                       unsigned short *pixels, int *is565)
{
    unsigned previous = _controlfp(0, 0);
    int ok;
    _controlfp(_PC_53 | _RC_NEAR, _MCW_PC | _MCW_RC);
    ok = submit(d, rgb, v, count, pixels, is565);
    _controlfp(previous, _MCW_PC | _MCW_RC);
    return ok;
}
