/* Internal allocation records for standalone repeating textures. */
#define ARENA_KB 2560
#define BLOCK 256
#define BLOCKS (ARENA_KB*1024/BLOCK)

typedef struct IndexPal {
    struct IndexPal *next;
    C3D_HTXPAL handle;
    unsigned refs,colors[256];
} IndexPal;

typedef struct {
    C3D_HTX handle;
    C3D_HTXPAL palette;
    IndexPal *shared;
    int wantVQ, wantCI;
    unsigned start, count, last, revision, shift;
    const CIF_Texture *request;
    unsigned wanted, target;
    unsigned sampler, registeredSampler;
} MapSlot;

typedef struct {
    LPDIRECTDRAWSURFACE surface;
    IndexPal *palettes;
    MapSlot slots[CIF_MAX_TEXTURES+1];
    unsigned short owner[BLOCKS], wanted[CIF_MAX_TEXTURES];
    unsigned capacity, clock, length;
} MapCache;
