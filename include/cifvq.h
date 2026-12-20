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

int CIF_ParseVQT(CIF_VQ *vq,const void *data,unsigned length);
#ifdef __cplusplus
}
#endif
#endif
