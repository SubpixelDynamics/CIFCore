/* DirectDraw may pad the Z surface differently from the primary (400x300).
   CIF consumes a linear array of words with exactly the drawing pitch. */
static int makeDepth(CIF_Device *d)
{
    LONG result;
    DDSURFACEDESC desc;
    if (d->z) {
        if (d->z->lpVtbl->IsLost(d->z)==DDERR_SURFACELOST) {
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

static int bindDepth(CIF_Device *d)
{
    LONG result;
    DDBLTFX fx;
    DDSURFACEDESC desc;
    int manual=d->manualZ;
    unsigned pitch=d->stats.pitch, last=(d->stats.height-1)*pitch+d->stats.width-1;
    volatile WORD *words;
    ZeroMemory(&fx,sizeof(fx));
    fx.dwSize=sizeof(fx);
    fx.dwFillDepth=0xffff;
    if (!manual && d->z->lpVtbl->Blt(d->z,NULL,NULL,NULL,DDBLT_DEPTHFILL|DDBLT_WAIT,&fx)!=DD_OK)
        manual=1;
    ZeroMemory(&desc,sizeof(desc));
    desc.dwSize=sizeof(desc);
    CHECK("lock depth",d->z->lpVtbl->Lock(d->z,NULL,&desc,DDLOCK_WAIT,NULL))
    words=(volatile WORD *)desc.lpSurface;
    if (!words || ((DWORD)words&7) || desc.lPitch<(LONG)(pitch*2)) {
        d->z->lpVtbl->Unlock(d->z,NULL);
        failure(d,"depth pitch/address",desc.lPitch);
        return 0;
    }
    if (manual || desc.lPitch!=(LONG)(pitch*2) || words[0]!=65535 || words[last]!=65535 ||
        words[(d->stats.height/2)*pitch+d->stats.width/2]!=65535) {
        d->manualZ=1;
        memset(desc.lpSurface,255,pitch*d->stats.height*2);
    }
    CHECK("unlock depth",d->z->lpVtbl->Unlock(d->z,NULL))
    STATE(SURF_Z_PTR,desc.lpSurface)
    STATE(SURF_Z_PITCH,pitch)
    ++d->stats.zClears;
    return 1;
fail:
    return 0;
}
