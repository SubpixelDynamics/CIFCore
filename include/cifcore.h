#ifndef CIFCORE_H
#define CIFCORE_H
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
typedef struct {
    const CIF_Vertex *vertices;
    unsigned count;
    int page; /* -1 for untextured triangles */
    int blend;
} CIF_Batch;
int CIF_PresentBatches(CIF_Device *device, unsigned rgb, const CIF_Page *pages,
                       const CIF_Batch *batches, unsigned total, unsigned short *pixels, int *is565);

/* One exclusive device. The caller owns the HWND and the log callback.
   Present consumes pre-clipped screen triangles and an RGB888 clear colour. */
CIF_Device *CIF_Open(void *window, unsigned width, unsigned height, CIF_Log log);
void CIF_Close(CIF_Device *device);
int CIF_Present(CIF_Device *device, unsigned rgb, const CIF_Vertex *vertices, unsigned count);
/* Copy the completed back buffer before flipping. Supply width*height words. */
int CIF_PresentCapture(CIF_Device *device, unsigned rgb, const CIF_Vertex *vertices,
                       unsigned count, unsigned short *pixels, int *is565);
const CIF_Stats *CIF_GetStats(const CIF_Device *device);

#ifdef __cplusplus
}
#endif
#endif
