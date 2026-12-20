/* Optional VC6 comparison against an isolated CIFDrv source snapshot.
   Its cache test supplies the Win32 reader and stand-ins for the UE SDK. */
#define main originalCacheTests
#include "tests/cache.cpp"
#undef main
#include "cifvq.h"

static unsigned total,masked,mipmapped;
static unsigned char fileBytes[4*1024*1024];

static bool compareFile(const char *name)
{
    FILE *f=fopen(name,"rb");
    unsigned length,i;
    CIF_VQ decoded;
    DWORD offsets[cu32MAX_TMAP_LEV],sizes[cu32MAX_TMAP_LEV],bytes;
    BYTE book[2048],*data=NULL;
    INT levels,w,h,reason;
    C3D_BOOL mask=0;
    bool match;
    if (!f) return false;
    length=fread(fileBytes,1,sizeof(fileBytes),f);
    fclose(f);
    if (!CIF_ParseVQT(&decoded,fileBytes,length)) return false;
    if (!CifLoadVQT(name,book,&levels,&w,&h,offsets,sizes,&data,&bytes,&reason,1,0,0,&mask))
        return false;
    match=levels==(INT)decoded.levels && w==(INT)decoded.width && h==(INT)decoded.height &&
        mask==decoded.masked && !memcmp(book,decoded.codebook,sizeof(book));
    for (i=0;match && i<decoded.levels;++i) {
        unsigned n=(decoded.width>>(i+1))*(decoded.height>>(i+1));
        match=sizes[i]==n && offsets[i]<=bytes && n<=bytes-offsets[i] &&
            !memcmp(data+offsets[i],decoded.indices[i],n);
    }
    appFree(data);
    if (match) {
        ++total;
        if (mask) ++masked;
        if (levels>1) ++mipmapped;
    }
    return match;
}

int main(int argc,char **argv)
{
    int i;
    if (argc<2) return 2;
    for (i=1;i<argc;++i) {
        char name[MAX_PATH];
        WIN32_FIND_DATAA item;
        HANDLE dir;
        unsigned start=total;
        if (strlen(argv[i])+7>=sizeof(name)) return 2;
        sprintf(name,"%s\\*.vqt",argv[i]);
        dir=FindFirstFileA(name,&item);
        if (dir==INVALID_HANDLE_VALUE) return 2;
        do {
            if (item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
            if (strlen(argv[i])+strlen(item.cFileName)+2>sizeof(name)) return 2;
            sprintf(name,"%s\\%s",argv[i],item.cFileName);
            if (!compareFile(name)) {
                fprintf(stderr,"VQT mismatch or read failure at %s\n",name);
                FindClose(dir);
                return 1;
            }
        } while (FindNextFileA(dir,&item));
        if (GetLastError()!=ERROR_NO_MORE_FILES) return 2;
        FindClose(dir);
        if (total==start) return 2;
        printf("%s matched %u files\n",argv[i],total-start);
    }
    printf("Matched %u codebooks and all mip indices, %u masked, %u mipmapped\n",
           total,masked,mipmapped);
    return 0;
}
