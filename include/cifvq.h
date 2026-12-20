#ifndef CIFVQ_H
#define CIFVQ_H
#ifdef __cplusplus
extern "C" {
#endif

#define CIF_VQ_LEVELS 11
/* The caller owns the source block for the lifetime of the index pointers.
   Four consecutive RGB565 words are one upper-left, upper-right, lower-left,
   lower-right codebook entry, independent of the display format. */
typedef struct {
    unsigned width,height,levels,masked;
    const unsigned char *indices[CIF_VQ_LEVELS];
    unsigned short codebook[1024];
} CIF_VQ;

/* Detailed errors let a caller preserve its existing file diagnostics.
   No buffers are allocated. On failure the output remains unchanged. */
typedef enum {
    CIF_VQT_OK = 0,
    CIF_VQT_BAD_TAG = 1,
    CIF_VQT_BAD_DIMENSIONS = 2,
    CIF_VQT_BAD_MIPS = 3,
    CIF_VQT_BAD_LENGTH = 4,
    CIF_VQT_BAD_ARGUMENT = 5
} CIF_VQTStatus;
CIF_VQTStatus CIF_DecodeVQT(CIF_VQ *vq,const void *data,unsigned length);
/* Convenience wrapper returns nonzero on success. */
int CIF_ParseVQT(CIF_VQ *vq,const void *data,unsigned length);
#ifdef __cplusplus
}
#endif
#endif
