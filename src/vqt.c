#include "cifvq.h"
#include <string.h>

static unsigned read32(const unsigned char *b)
{
    return b[0]|(b[1]<<8)|(b[2]<<16)|((unsigned)b[3]<<24);
}

/* ATI's linear VQT container, including UVQConv's native 565 tag and
   older 1555 codebooks. The input need not be naturally aligned. */
CIF_VQTStatus CIF_DecodeVQT(CIF_VQ *vq,const void *data,unsigned length)
{
    const unsigned char *b=data;
    unsigned width,height,packed,mask,n=0,i,offset=2068;
    if (!vq || !b) return CIF_VQT_BAD_ARGUMENT;
    if (length<offset) return CIF_VQT_BAD_LENGTH;
    if ((b[0]!='0' && b[0]!='1') || memcmp(b+1,"tqv",3)) return CIF_VQT_BAD_TAG;
    height=read32(b+4); width=read32(b+8); packed=read32(b+12);
    if (width<8 || width>1024 || height<8 || height>1024 ||
        (width&(width-1)) || (height&(height-1)) || ((packed>>12)&15)!=8) return CIF_VQT_BAD_DIMENSIONS;
    mask=packed&4095;
    if (!mask || (mask&(mask+1))) return CIF_VQT_BAD_MIPS;
    while (mask) {
        if (n>=CIF_VQ_LEVELS || (width>>n)<2 || (height>>n)<2) return CIF_VQT_BAD_MIPS;
        offset+=((width>>n)/2)*((height>>n)/2);
        mask>>=1;
        ++n;
    }
    if (offset!=length) return CIF_VQT_BAD_LENGTH;
    memset(vq,0,sizeof(*vq));
    vq->width=width; vq->height=height; vq->levels=n;
    vq->masked=(packed>>16)&1;
    for (i=0;i<1024;++i) {
        unsigned word=b[20+i*2]|(b[21+i*2]<<8);
        if (*b=='0') word=((word&0x7fe0)<<1)|((word>>4)&32)|(word&31);
        vq->codebook[i]=(unsigned short)word;
    }
    offset=2068;
    for (i=0;i<n;++i) {
        vq->indices[i]=b+offset;
        offset+=((width>>i)/2)*((height>>i)/2);
    }
    return CIF_VQT_OK;
}

int CIF_ParseVQT(CIF_VQ *vq,const void *data,unsigned length)
{
    return CIF_DecodeVQT(vq,data,length)==CIF_VQT_OK;
}
