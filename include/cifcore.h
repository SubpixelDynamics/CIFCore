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
   Input images are power-of-two ARGB1555, owned by the caller. */
#define CIF_MAX_TEXTURES 4096
typedef struct {
    const unsigned short *texels;
    unsigned id, revision;
    unsigned width, height;
    const CIF_VQ *vq; /* optional, base level uses this texture's dimensions */
} CIF_Texture;
enum {
    CIF_DEPTH = 1, CIF_WRITE_DEPTH = 2, CIF_EQUAL = 4,
    CIF_LINEAR = 8, CIF_MASKED = 16, CIF_MODULATE = 32,
    CIF_PERSPECTIVE = 64, CIF_DEPTH_ALWAYS = 128
};
enum { CIF_OPAQUE, CIF_ALPHA, CIF_MULTIPLY, CIF_ADD };
typedef struct {
    const CIF_Vertex *vertices;
    unsigned count;
    int page; /* -1 for vertex colour or a standalone texture */
    int blend;
    const CIF_Texture *texture; /* page must be -1 */
    unsigned flags;
} CIF_Batch;
void CIF_FreeTextures(CIF_Device *device);
int CIF_PresentBatches(CIF_Device *device, unsigned rgb, const CIF_Page *pages,
                       const CIF_Batch *batches, unsigned total, unsigned short *pixels, int *is565);

/* One exclusive device. The caller owns the HWND and the log callback.
   Present consumes pre-clipped screen triangles and an RGB888 clear colour. */
CIF_Device *CIF_Open(void *window, unsigned width, unsigned height, CIF_Log log);
void CIF_Close(CIF_Device *device);
/* Flip is the default. Call after Open to opt into copying the rendered
   frame to the primary surface. Unsupported copies revert to Flip. */
void CIF_SetBlitPresent(CIF_Device *device, int enabled);
int CIF_Present(CIF_Device *device, unsigned rgb, const CIF_Vertex *vertices, unsigned count);
/* Copy the completed back buffer before presentation. Supply width*height words. */
int CIF_PresentCapture(CIF_Device *device, unsigned rgb, const CIF_Vertex *vertices,
                       unsigned count, unsigned short *pixels, int *is565);
const CIF_Stats *CIF_GetStats(const CIF_Device *device);

#ifdef __cplusplus
}
#endif
#endif
