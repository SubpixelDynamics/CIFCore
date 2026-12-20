# CIFCore

Single-device x86 static library for 16-bit fullscreen DirectDraw and ATI 3D CIF.
The first consumer is Quake2-CIF. The public C interface in
[include/cifcore.h](include/cifcore.h) takes a caller-owned window, a log
callback and pre-clipped Gouraud triangles. No engine SDK is required.

## Build

Run `build.cmd` from a Windows command prompt. The result is
a pair of VC6 SP6 archives, `build\CIFCore_MT.lib` for /MT and
`build\CIFCore_MD.lib` for /MD. Match the consumer's runtime.
The VQT parser is a separate object in both archives. Linking only
`CIF_DecodeVQT` or `CIF_ParseVQT` requires no display driver, window,
DirectDraw, or version.lib. The former reports detailed format errors.
The latter returns a boolean. Both leave output untouched on failure.
Override these environment variables
when the dependencies are located elsewhere.

| Variable | Default relative to this repo |
|---|---|
| CIFVSDIR | `..\VC6-SP6` with activate.cmd and VC98 |
| CIFSDK | `..\Original\3d_rage_pro_sdk_4.1\ragesdk\include` |

Link with kernel32.lib, user32.lib and version.lib. The implementation uses
the bundled VC6 DirectDraw header and an external ATI SDK 4.1 header.
DirectDraw and ATI entry points are resolved at runtime. The installed ATI
display driver must supply ATI3DCIF.DLL.

## Contract

Call CIF_Open on the window thread with a valid HWND. A null result means
initialization failed and resources have been released. Call CIF_Present
only while active. Supply RGB888 clear colour and a multiple of three vertices
in screen pixels with floating point colour channels from 0 to 255. Keep the
array alive until the call returns. Pitch is reported in pixels after locking.
The returned statistics belong to the device. Close before destroying the window.

Submission temporarily selects 53-bit x87 precision with round-to-nearest
and restores the caller's precision and rounding on return. In Quake II
3.14 with CIF 4.10.1.2628 under 86Box, the previous path reported successful
draws but left only the clear colour. CIF_PresentCapture can read back the
completed surface after RenderEnd and before presentation into caller-owned storage.

The default is a blocking DirectDraw Flip. To copy from the back buffer to
the primary surface instead, call `CIF_SetBlitPresent(device, 1)` after
CIF_Open. This can tear. The flip chain remains allocated. An unsupported
copy reverts to Flip for the current frame and later frames. A lost surface
ends the frame, allowing restoration before the next submission.

The implementation follows CIFDrv's device setup order, three export forms,
pixel pitch conversion, per-frame target binding and flip-chain handling.
There is no dependency on CIFDrv. CIF_PresentBatches draws ordered triangle
lists with opaque, source-alpha, multiplicative or additive blending.
Page -1 selects vertex colour when the standalone texture pointer is null.
The caller owns three optional 512x512 ARGB1555 pages and increments a nonzero
revision on edits. Each referenced page uses 512 KiB of DirectDraw video
memory. Registrations are refreshed before RenderBegin and detached before
RenderEnd. RGB555 uses alpha masking. The RGB565 path reserves black for
chroma key transparency. The caller clips geometry before submission.
For standalone textures provide stable ids and dimensions, a nonzero
revision and tightly packed power-of-two ARGB1555 texels (up to 1024 per
side). Edit the revision when pixels change. Call CIF_FreeTextures between
levels before reusing ids. A DirectDraw video surface holds the registered
maps. The cache pins this frame's requests, evicts older registrations,
repacks on fragmentation and can downsample the largest visible maps to fit.
If a new HUD page cannot be allocated, the renderer frees the level
arena and retries the HUD allocation before rebuilding the arena.
Check arenaBytes, usedBytes, mapUploads, evictions and reduced for pressure.
An eviction counts a texture unregistration including a revised lightmap.
A reduction counts one resolution step on one frame. mapBytes counts
index or RGB data copied to the arena, excluding palettes and HUD pages.
Depth batches allocate a separate 16-bit Z target. DirectDraw clears its
visible rows. CIF reads Z with the colour buffer pitch, so a wider allocation
may expose gaps between rows. The CPU fills just those gaps. A rejected
clear or stale sample selects the full CPU clear for the rest of the session.

Clip to the viewport
before submission. Use screen-space x/y, z in [0,65535], w=1/distance
and s=u*w, t=v*w for perspective texturing. Use w=1 for 2D.
For an inset view, draw two flat triangles covering that rectangle with
`CIF_DEPTH | CIF_WRITE_DEPTH | CIF_DEPTH_ALWAYS` and Z=65535 before
submitting the inset geometry. This resets the covered Z values in order.

Optional VQ textures use `CIF_ParseVQT` from cifvq.h. The reader accepts
linear 0tqv and 1tqv files, checks the exact length and contiguous chain,
and converts legacy codebooks to RGB565. The renderer registers the base
index level. Keep both the parsed record and source data alive until
`CIF_FreeTextures`. Provide ordinary RGB pixels as well. CIFCore retries
the same frame in RGB if the driver rejects a palette or VQ registration.
The library tracks arena bytes for the index data separately from the
driver's palette storage. Run `test.cmd` for the container tests.

Quake2-CIF/test.cmd exercises the library through a hidden renderer and simulated drivers.

### Optional comparison against CIFDrv

`tests\cifdrv-parity.cmd` accepts an unmodified CIFDrv source snapshot
and one or more directories containing converted .VQT files. The test
compiles the original CifLoadVQT using CIFDrv's cache test stubs and
compares dimensions, masks, all 1,024 codebook words, and every mip
index byte against CIFCore. The reference used here is
`84ca77d483dae43b815c4e90564bf88f1fa440d7`. No SDK or game files
are copied into the repository.

An engine using this reader owns the source block, file I/O, mip selection,
aligned staging and driver registration. Copy the selected index data before
releasing the block. In the VC6 /MD builds of Unreal 225f, 226f and UT, use
`CIFCore_MD.lib` and include `cifvq.h` from C++. The interface already has
C linkage. The existing engine actor, texture cache, DirectDraw and
presentation code can remain unchanged.

The ATI header and runtime remain external. Review SDK terms and source
provenance before distributing the library. No SDK files are included.
