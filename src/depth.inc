/* DirectDraw may pad the Z surface differently from the primary (400x300).
   CIF consumes a linear array of words with exactly the drawing pitch. */
static int makeDepth(CIF_Device *d)
{
    LONG result;
    DDSURFACEDESC desc;
    if (d->z) {
        if (d->z->lpVtbl->IsLost(d->z)==DDERR_SURFACELOST) {
            d->depthPitch=0;
            CHECK("restore depth",d->z->lpVtbl->Restore(d->z))
        }
        return 1;
    }
    if (!(d->stats.caps1 & C3D_CAPS1_Z_BUFFER)) {
        failure(d,"no hardware depth",d->stats.caps1);
        return 0;
    }
    ZeroMemory(&desc,sizeof(desc));
    desc.dwSize=sizeof(desc);
    desc.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_ZBUFFERBITDEPTH;
    desc.dwWidth=d->stats.width;
    desc.dwHeight=d->stats.height;
    desc.ddsCaps.dwCaps=DDSCAPS_ZBUFFER|DDSCAPS_VIDEOMEMORY;
    desc.dwZBufferBitDepth=16;
    CHECK("create depth",d->dd->lpVtbl->CreateSurface(d->dd,&desc,&d->z,NULL))
    CHECK("attach depth",d->back->lpVtbl->AddAttachedSurface(d->back,d->z))
    return 1;
fail:
    if (d->z) { d->z->lpVtbl->Release(d->z); d->z=NULL; }
    return 0;
}

static int bindDepth(CIF_Device *d,int clear)
{
    LONG result;
    DDBLTFX fx;
    DDSURFACEDESC desc;
    int manual=d->manualZ;
    unsigned pitch=d->stats.pitch, width=d->stats.width, height=d->stats.height;
    unsigned stride;
    volatile WORD *words;
    /* A restored or newly allocated surface has no usable Z values.
       A different draw pitch also changes the layout CIF reads. */
    if (d->depthPitch!=pitch) clear=1;
    d->depthPitch=0;
    ZeroMemory(&fx,sizeof(fx));
    fx.dwSize=sizeof(fx);
    fx.dwFillDepth=0xffff;
    if (clear && !manual && d->z->lpVtbl->Blt(d->z,NULL,NULL,NULL,DDBLT_DEPTHFILL|DDBLT_WAIT,&fx)!=DD_OK)
        manual=1;
    ZeroMemory(&desc,sizeof(desc));
    desc.dwSize=sizeof(desc);
    CHECK("lock depth",d->z->lpVtbl->Lock(d->z,NULL,&desc,DDLOCK_WAIT,NULL))
    words=(volatile WORD *)desc.lpSurface;
    if (!words || ((DWORD)words&7) || desc.lPitch<(LONG)(pitch*2) || (desc.lPitch&1) ||
        (DWORD)desc.lPitch>0xffffffffu/height ||
        (desc.dwWidth && desc.dwWidth<width) || (desc.dwHeight && desc.dwHeight<height)) {
        d->z->lpVtbl->Unlock(d->z,NULL);
        failure(d,"depth pitch/address",desc.lPitch);
        return 0;
    }
    stride=desc.lPitch/2;
    /* Check the rows DirectDraw actually filled, before interpreting the
       allocation with CIF's draw pitch. Retain the full CPU fallback for
       drivers that reject the clear or leave stale samples behind. */
    if (clear && (manual || words[0]!=65535 || words[(height-1)*stride+width-1]!=65535 ||
        words[(height/2)*stride+width/2]!=65535)) {
        d->manualZ=1;
        memset(desc.lpSurface,255,((height-1)*pitch+width)*2);
    } else if (clear && stride!=pitch) {
        /* CIF sees some of DirectDraw's padding as pixels. Complete those
           gaps only, stopping at the end of the last visible CIF row. */
        unsigned limit=(height-1)*pitch+width, gap=stride-width, at;
        for (at=width; at<limit; at+=stride)
            memset((WORD *)desc.lpSurface+at,255,2*(limit-at<gap ? limit-at : gap));
    }
    CHECK("unlock depth",d->z->lpVtbl->Unlock(d->z,NULL))
    STATE(SURF_Z_PTR,desc.lpSurface)
    STATE(SURF_Z_PITCH,pitch)
    d->depthPitch=pitch;
    if (clear) ++d->stats.zClears;
    return 1;
fail:
    return 0;
}
