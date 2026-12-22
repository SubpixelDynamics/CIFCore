#ifndef CIFCORE_H
#define CIFCORE_H
#include "cifvq.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct CIF_Device CIF_Device;
typedef void (*CIF_Log)(const char *message);
typedef struct {
    float x, y, z, s, t, w, r, g, b, a;
} CIF_Vertex;

typedef struct {
    unsigned width, height, pitch, frames, errors, restores;
    unsigned uploads, batches;
    unsigned arenaBytes, usedBytes, evictions, reduced, mapUploads, zClears, mapsUsed;
    unsigned vqUploads, vqFallbacks, vqResident, vqBytes, vqUsed, mapBytes, visibleBytes;
    unsigned caps1, caps2, ram, asic, revision;
    char version[48];
} CIF_Stats;

/* CPU-owned, row-major ARGB1555 pages. Increment revision after editing.
   Slots identify a stable page until device shutdown. */
#define CIF_PAGE_SIZE 512
#define CIF_PAGE_COUNT 3
typedef struct {
    const unsigned short *texels;
    unsigned revision;
} CIF_Page;
/* Caller-assigned ids 1..CIF_MAX_TEXTURES remain stable until FreeTextures.
   Input images are caller-owned, with power-of-two dimensions. Texels
   default to ARGB1555. Explicit formats are selected on the batch. */
#define CIF_MAX_TEXTURES 4096
typedef struct {
    const unsigned short *texels;
    unsigned id, revision;
    unsigned width, height;
    const CIF_VQ *vq; /* optional, base level uses this texture's dimensions */
} CIF_Texture;
/* CIF_MAP_CI8 only. Supply &map.base, byte indices and 256 0x00RRGGBB
   entries. Index zero is transparent with CIF_MASKED. The backend expands
   to 1555 when a driver does not support indexed textures. */
typedef struct {
    CIF_Texture base;
    const unsigned char *indices;
    const unsigned *colors;
} CIF_IndexedTexture;
typedef struct {
    unsigned uploads,bytes,resident,fallbacks,palettes;
} CIF_IndexedStats;
const CIF_IndexedStats *CIF_GetIndexedStats(const CIF_Device *device);
enum {
    CIF_DEPTH = 1, CIF_WRITE_DEPTH = 2, CIF_EQUAL = 4,
    CIF_LINEAR = 8, CIF_MASKED = 16, CIF_MODULATE = 32,
    CIF_PERSPECTIVE = 64, CIF_DEPTH_ALWAYS = 128,
    /* Explicit standalone texel formats. The default retains display-format
       conversion from 1555. Use the same sampler flags for each id per pass. */
    CIF_MAP_565 = 256, CIF_MAP_4444 = 512, CIF_MAP_1555 = 1024,
    CIF_CLAMP_S = 2048, CIF_CLAMP_T = 4096, CIF_TEX_ALPHA = 8192,
    CIF_MAP_CI8 = 16384, CIF_FOG = 32768, CIF_ZERO_KEY = 65536
};
enum { CIF_OPAQUE, CIF_ALPHA, CIF_MULTIPLY, CIF_ADD, CIF_ALPHA_ADD };
typedef struct {
    const CIF_Vertex *vertices;
    unsigned count;
    int page; /* -1 for vertex colour or a standalone texture */
    int blend;
    const CIF_Texture *texture; /* page must be -1 */
    unsigned flags;
} CIF_Batch;
/* Optional per-pass CPU timings (microseconds, including driver waits).
   The caller owns the record until detached. Reset on each submission. */
#define CIF_HAS_PASS_PROFILE 1
typedef struct {
    unsigned prepare,clear,lock,setup,draw,end,present;
    unsigned switches,states,lists,merged;
} CIF_PassProfile;
void CIF_SetPassProfile(CIF_Device *device,CIF_PassProfile *record);
/* Allow merging opaque depth-writing batches across disjoint bounds. */
#define CIF_COALESCE 16
void CIF_FreeTextures(CIF_Device *device);
int CIF_PresentBatches(CIF_Device *device, unsigned rgb, const CIF_Page *pages,
                       const CIF_Batch *batches, unsigned total, unsigned short *pixels, int *is565);
/* Ordered passes for clients which interleave draws and CPU framebuffer I/O.
   Default target is the back surface. Clear, depth reset and flip are explicit. */
enum {
    CIF_CLEAR_COLOR=1, CIF_CLEAR_DEPTH=2, CIF_FLIP=4, CIF_FRONT=8
};
int CIF_SubmitBatches(CIF_Device *device, unsigned rgb, const CIF_Page *pages,
                      const CIF_Batch *batches, unsigned total, unsigned short *pixels,
                      int *is565, unsigned actions);
/* Region transfers use packed RGB565, with a signed pitch in bytes. */
int CIF_Transfer565(CIF_Device *device, int back, int write,
                    unsigned x, unsigned y, unsigned width, unsigned height,
                    void *pixels, int pitch);

/* One exclusive device. The caller owns the HWND and the log callback.
   Present consumes pre-clipped screen triangles and an RGB888 clear colour. */
CIF_Device *CIF_Open(void *window, unsigned width, unsigned height, CIF_Log log);
void CIF_Close(CIF_Device *device);
/* Flip is the default. Call after Open to opt into copying the rendered
   frame to the primary surface. Unsupported copies revert to Flip. */
void CIF_SetBlitPresent(CIF_Device *device, int enabled);
/* 0 disables dithering, 1 enables it. -1 restores the default
   (on for untextured passes) where supported. */
void CIF_SetDither(CIF_Device *device, int enabled);
/* For CIF_FOG batches, use opaque blending and visibility in vertex alpha. */
int CIF_SetFogColor(CIF_Device *device, unsigned rgb);
/* Primary-surface gamma, when offered by DirectDraw in exclusive mode.
   NULL restores the original ramp. Does not modify framebuffer readbacks. */
int CIF_SetGammaCurve(CIF_Device *device, const unsigned char *curve);
int CIF_Present(CIF_Device *device, unsigned rgb, const CIF_Vertex *vertices, unsigned count);
/* Copy the completed back buffer before presentation. Supply width*height words. */
int CIF_PresentCapture(CIF_Device *device, unsigned rgb, const CIF_Vertex *vertices,
                       unsigned count, unsigned short *pixels, int *is565);
const CIF_Stats *CIF_GetStats(const CIF_Device *device);

#ifdef __cplusplus
}
#endif
#endif
