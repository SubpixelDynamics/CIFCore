/* Private to device.c. No driver registration or eviction inside a pass. */
static int releaseMap(CIF_Device *d, MapSlot *s)
{
    if (s->handle) {
        LONG ec=d->TextureUnreg(s->handle);
        if (ec) { failure(d,"TextureUnreg(map)",ec); return 0; }
        s->handle=NULL;
        memset(d->cache.owner+s->start,0,s->count*sizeof(unsigned short));
        d->stats.usedBytes-=s->count*BLOCK;
        ++d->stats.evictions;
        if (s->palette) d->stats.vqBytes-=s->count*BLOCK;
        s->count=0;
    }
    if (s->palette) {
        LONG ec=d->PaletteDestroy(s->palette);
        if (ec) { failure(d,"TexturePaletteDestroy",ec); return 0; }
        s->palette=NULL;
        --d->stats.vqResident;
    }
    return 1;
}

static int flushMaps(CIF_Device *d)
{
    int i;
    for (i=1;i<=CIF_MAX_TEXTURES;++i)
        if (!releaseMap(d,&d->cache.slots[i])) return 0;
    return 1;
}

void CIF_FreeTextures(CIF_Device *d)
{
    if (!d || !d->cache.surface) return;
    if (!flushMaps(d)) return;
    d->cache.surface->lpVtbl->Release(d->cache.surface);
    memset(&d->cache,0,sizeof(d->cache));
    d->stats.arenaBytes=d->stats.usedBytes=d->stats.mapsUsed=0;
    d->stats.vqUsed=d->stats.visibleBytes=0;
}

static int arena(CIF_Device *d)
{
    DDSURFACEDESC desc;
    MapCache *c=&d->cache;
    LONG result;
    int kb;
    if (c->surface) {
        if (c->surface->lpVtbl->IsLost(c->surface)==DDERR_SURFACELOST) {
            if (!flushMaps(d)) return 0;
            CHECK("restore arena",c->surface->lpVtbl->Restore(c->surface))
        }
        return 1;
    }
    /* Leave room for the GUI atlas when entering a map without a loading screen. */
    kb=ARENA_KB;
    if (d->stats.ram && d->stats.ram<=4*1024*1024 && d->stats.width>=640) kb=1536;
    ZeroMemory(&desc,sizeof(desc));
    desc.dwSize=sizeof(desc);
    desc.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT;
    desc.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY;
    desc.dwWidth=1024;
    for (; kb>=256; kb-=128) {
        desc.dwHeight=kb/2;
        result=d->dd->lpVtbl->CreateSurface(d->dd,&desc,&c->surface,NULL);
        if (!result && c->surface) {
            d->stats.arenaBytes=kb*1024;
            c->capacity=d->stats.arenaBytes/BLOCK;
            return 1;
        }
    }
    failure(d,"texture arena",result);
fail:
    return 0;
}

static unsigned lg2size(unsigned value)
{
    unsigned result=0;
    while (value>1) { value>>=1; ++result; }
    return result;
}

static unsigned dim(unsigned value,unsigned shift)
{
    return (value>>shift)>0 ? value>>shift : 1;
}

static unsigned blocksFor(const CIF_Texture *m,unsigned shift)
{
    return (dim(m->width,shift)*dim(m->height,shift)*2+BLOCK-1)/BLOCK;
}

static int fitMaps(CIF_Device *d)
{
    MapCache *c=&d->cache;
    unsigned i,j,n=0,largest,index,need; /* storage blocks */
    MapSlot *s;
    for (i=0;i<c->length;++i) {
        s=&c->slots[c->wanted[i]];
        s->target=0;
        s->wantVQ=!d->noVQ && s->request->vq!=NULL;
        if (s->wantVQ) {
            const CIF_VQ *vq=s->request->vq;
            if (vq->width!=s->request->width || vq->height!=s->request->height ||
                !vq->levels || !vq->indices[0]) s->wantVQ=0;
        }
        s->wanted=s->wantVQ ? (s->request->width*s->request->height/4+BLOCK-1)/BLOCK :
                               blocksFor(s->request,0);
        n+=s->wanted;
    }
    while (n>c->capacity) {
        largest=1; index=0;
        for (i=0;i<c->length;++i) {
            s=&c->slots[c->wanted[i]];
            if (s->wanted>largest) { largest=s->wanted; index=c->wanted[i]; }
        }
        if (!index) { failure(d,"visible texture budget",n); return 0; }
        s=&c->slots[index];
        /* A half-size RGB map would be larger than full-size VQ. */
        if (s->wantVQ) { s->target=1; s->wantVQ=0; }
        s->wanted=blocksFor(s->request,++s->target);
        n-=largest-s->wanted;
        ++d->stats.reduced;
    }
    d->stats.visibleBytes=n*BLOCK;
    d->stats.vqUsed=0;
    for (i=0;i<c->length;++i) d->stats.vqUsed+=c->slots[c->wanted[i]].wantVQ;
    /* Place the largest maps first to keep a compact working set. */
    for (i=1;i<c->length;++i) {
        index=c->wanted[i];
        need=c->slots[index].wanted;
        for (j=i;j && c->slots[c->wanted[j-1]].wanted<need;--j)
            c->wanted[j]=c->wanted[j-1];
        c->wanted[j]=(unsigned short)index;
    }
    return 1;
}

static int reserveMap(CIF_Device *d, MapSlot *s)
{
    MapCache *c=&d->cache;
    unsigned j,span,oldest;
    MapSlot *victim;
    for (;;) {
        span=0;
        for (j=0;j<c->capacity;++j) {
            unsigned id=c->owner[j];
            if (id) { j=c->slots[id].start+c->slots[id].count-1; span=0; }
            else if (++span==s->wanted) { s->start=j+1-span; return 1; }
        }
        oldest=c->clock; victim=NULL;
        for (j=0;j<c->capacity;) {
            MapSlot *item;
            if (!c->owner[j]) { ++j; continue; }
            item=&c->slots[c->owner[j]];
            if (item->last<oldest) { oldest=item->last; victim=item; }
            j+=item->count;
        }
        if (!victim) return 0; /* fragmented, repack before rendering */
        if (!releaseMap(d,victim)) return -1;
    }
}

static int registerMap(CIF_Device *d, MapSlot *s, BYTE *base)
{
    const CIF_Texture *m=s->request;
    unsigned w=dim(m->width,s->target), h=dim(m->height,s->target);
    unsigned x,y,i;
    WORD *dst=(WORD *)(base+s->start*BLOCK);
    C3D_TMAP t;
    C3D_HTX handle=NULL;
    LONG result;
    if (s->wantVQ) {
        result=d->PaletteCreate(C3D_ECI_TMAP_VQ,(void *)m->vq->codebook,&s->palette);
        if (result || !s->palette) {
            s->palette=NULL;
            d->noVQ=1;
            return 0;
        }
        ++d->stats.vqResident;
        CopyMemory(dst,m->vq->indices[0],w*h/4);
    } else if (!s->target && d->format==C3D_EPF_RGB1555)
        CopyMemory(dst,m->texels,w*h*2);
    else for (y=0;y<h;++y) {
        const WORD *row=m->texels+(y<<s->target)*m->width;
        for (x=0;x<w;++x) {
            WORD v=row[x<<s->target];
            if (d->format==C3D_EPF_RGB565) {
                WORD value=(WORD)(((v&0x7fe0)<<1)|(v&31)|((v>>4)&32));
                v=(v&0x8000) ? (value ? value : 1) : 0;
            }
            dst[y*w+x]=v;
        }
    }
    ZeroMemory(&t,sizeof(t));
    t.u32Size=sizeof(t);
    t.u32MaxMapXSizeLg2=lg2size(w);
    t.u32MaxMapYSizeLg2=lg2size(h);
    t.apvLevels[0]=dst;
    t.eTexFormat=d->format==C3D_EPF_RGB1555 ? C3D_ETF_RGB1555 : C3D_ETF_RGB565;
    if (s->wantVQ) {
        t.eTexFormat=C3D_ETF_VQ;
        t.htxpalTexPalette=s->palette;
        for (i=1;i<cu32MAX_TMAP_LEV;++i) t.apvLevels[i]=dst;
    }
    result=d->TextureReg(&t,&handle);
    if (result || !handle) {
        if (s->palette) {
            d->noVQ=1;
            releaseMap(d,s);
        } else failure(d,"TextureReg(map)",result);
        return 0;
    }
    if (s->palette) {
        ++d->stats.vqUploads;
        d->stats.vqBytes+=s->wanted*BLOCK;
    }
    d->stats.mapBytes+=s->wantVQ ? w*h/4 : w*h*2;
    s->handle=handle;
    s->count=s->wanted;
    s->revision=m->revision;
    s->shift=s->target;
    for (i=0;i<s->count;++i) d->cache.owner[s->start+i]=(unsigned short)m->id;
    d->stats.usedBytes+=s->count*BLOCK;
    ++d->stats.mapUploads;
    return 1;
}

static int prepareMaps(CIF_Device *d,const CIF_Batch *batches,unsigned total)
{
    MapCache *c=&d->cache;
    unsigned i;
    int pass,ok,room,dirty=0,wasDisabled=d->noVQ;
    DDSURFACEDESC desc;
    LONG result;
    c->length=0;
    if (!++c->clock) {
        if (!flushMaps(d)) return 0;
        ZeroMemory(c->slots,sizeof(c->slots));
        ++c->clock;
    }
    for (i=0;i<total;++i) {
        const CIF_Texture *m=batches[i].texture;
        MapSlot *s;
        if (!m) continue;
        if (!m->id || m->id>CIF_MAX_TEXTURES || !m->texels ||
            !m->width || !m->height || m->width>1024 || m->height>1024 ||
            (m->width&(m->width-1)) || (m->height&(m->height-1))) return 0;
        s=&c->slots[m->id];
        if (s->last==c->clock) { if (s->request!=m) return 0; continue; }
        c->wanted[c->length++]=(unsigned short)m->id;
        s->last=c->clock;
        s->request=m;
    }
    d->stats.vqUsed=d->stats.visibleBytes=0;
    d->stats.mapsUsed=c->length;
    if (!c->length) return 1;
    if (!arena(d) || !fitMaps(d)) return 0;
    for (i=0;i<c->length;++i) {
        MapSlot *s=&c->slots[c->wanted[i]];
        if (s->handle && s->revision==s->request->revision && s->shift==s->target && !!s->palette==s->wantVQ) continue;
        if (!releaseMap(d,s)) return 0;
        dirty=1;
    }
    if (!dirty) return 1;
    ZeroMemory(&desc,sizeof(desc));
    desc.dwSize=sizeof(desc);
    CHECK("arena lock",c->surface->lpVtbl->Lock(c->surface,NULL,&desc,DDLOCK_WAIT,NULL))
    ok=desc.lpSurface && desc.lPitch>=2048;
    if (!ok) failure(d,"arena layout",desc.lPitch);
    for (pass=0;ok && pass<2;++pass) {
        for (i=0;i<c->length;++i) {
            MapSlot *s=&c->slots[c->wanted[i]];
            if (s->handle) continue;
            room=reserveMap(d,s);
            if (room==0) break;
            if (room<0 || !registerMap(d,s,(BYTE *)desc.lpSurface)) { ok=0; break; }
        }
        if (!ok || i==c->length) break;
        ok=!pass && flushMaps(d);
    }
    CHECK("arena unlock",c->surface->lpVtbl->Unlock(c->surface,NULL))
    if (!ok && !wasDisabled && d->noVQ) {
        ++d->stats.vqFallbacks;
        d->log("VQ registration unavailable, retrying with RGB textures");
        if (!flushMaps(d)) return 0;
        return prepareMaps(d,batches,total);
    }
    return ok;
fail:
    return 0;
}
