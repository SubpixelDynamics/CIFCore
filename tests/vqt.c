#include <stdio.h>
#include <string.h>
#include "cifvq.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"VQT check failed at line %d\n",__LINE__); return 1; } } while(0)

int main(void)
{
    CIF_VQ v;
    unsigned char block[2100], *p=block+1;
    unsigned length=2068+16;
    memset(block,0,sizeof(block));
    memcpy(p,"1tqv",4);
    p[4]=p[8]=8;
    p[12]=1; p[13]=128;
    p[20]=0xe0; p[21]=3;
    CHECK(CIF_ParseVQT(&v,p,length));
    CHECK(v.width==8 && v.height==8 && v.levels==1 && v.indices[0]==p+2068);
    CHECK(!v.masked && v.codebook[0]==0x03e0);
    p[0]='0';
    p[14]=1;
    CHECK(CIF_ParseVQT(&v,p,length));
    CHECK(v.masked && v.codebook[0]==0x07e0);
    p[12]=7;
    CHECK(CIF_ParseVQT(&v,p,length+5));
    CHECK(v.levels==3 && v.indices[1]==p+2084 && v.indices[2]==p+2088);
    CHECK(CIF_DecodeVQT(&v,p,length+4)==CIF_VQT_BAD_LENGTH);
    CHECK(v.levels==3 && v.indices[2]==p+2088);
    CHECK(!CIF_ParseVQT(&v,p,length+6));
    p[12]=5;
    CHECK(CIF_DecodeVQT(&v,p,length+1)==CIF_VQT_BAD_MIPS);
    p[12]=15;
    CHECK(!CIF_ParseVQT(&v,p,length+5));
    p[12]=1; p[8]=9;
    CHECK(CIF_DecodeVQT(&v,p,length)==CIF_VQT_BAD_DIMENSIONS);
    p[8]=8; p[13]=64;
    CHECK(!CIF_ParseVQT(&v,p,length));
    p[13]=128; p[0]='9';
    CHECK(!CIF_ParseVQT(&v,p,length));
    CHECK(CIF_DecodeVQT(&v,p,length)==CIF_VQT_BAD_TAG);
    CHECK(!CIF_ParseVQT(&v,p,12));
    CHECK(CIF_DecodeVQT(NULL,p,length)==CIF_VQT_BAD_ARGUMENT);
    CHECK(CIF_DecodeVQT(&v,NULL,length)==CIF_VQT_BAD_ARGUMENT);
    puts("VQT 1555/565, masks, unaligned input, dimensions, mips and lengths OK");
    return 0;
}
