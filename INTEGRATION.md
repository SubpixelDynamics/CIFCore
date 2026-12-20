# Interfacing CIFCore with existing engines

## Current boundary

Quake2-CIF uses the C interface in `include/cifcore.h` and links
`CIFCore_MT.lib`. The renderer owns the Win32 window and Quake II
refresh API, cvars, source data, visibility, transforms, clipping and
pass ordering. It hands screen-space triangles, page revisions and
texture IDs to `CIF_PresentBatches`. `src/device.c`, `src/depth.inc` and
`src/cache.inc` manage the flip chain, surface loss, Z target, CIF state
and resident registrations. Free the world's registrations before reusing
a texture ID. Keep CPU pixel data available for re-upload.

CIFDrv has a different frame lifecycle. `UCIFRenderDevice::Lock` and
`Unlock` bracket submissions. `DrawComplexSurface`, `DrawGouraudPolygon`
and `DrawTile` consume UE1 types. `FCifTextureCache` understands engine
cache IDs, precaching, mip selection, real-time textures and deferred
release. `FCifDDraw` owns its DirectDraw objects. The isolated integration
keeps all of these owners. Linking the reader does not create a second
CIF context or change a display mode.

## VQT reader

The first shared unit is `src/vqt.c`. Include `cifvq.h`, link the archive
matching the project's CRT, and call `CIF_DecodeVQT` on the full file.
It validates dimensions, linear level lengths and a contiguous mip mask.
For the UVQConv files used here, 0tqv denotes legacy 1555 words and 1tqv
denotes 565. The returned codebook contains RGB565 words. Index pointers
borrow from the original file. No engine allocator crosses the ABI.

The VC6 trial replaces the format parsing inside `CifLoadVQT` in
`Src/CifTextureCache.cpp` at CIFDrv commit
`84ca77d483dae43b815c4e90564bf88f1fa440d7`. Its ANSI file APIs, exact
mip choice, 32-byte staging alignment, mask policy, tiling, palette lifetime
and fallback handling stay in CIFDrv. Errors 1 through 4 preserve the
existing diagnostic buckets. The build uses /MD for each engine DLL and
/MT for the console tests. This is an isolated experiment. Adopting it
in CIFDrv also requires updating its dependency provisioning, IDE build
configurations and CI to supply a matching archive.

## Further extraction

1. Compare decoded data before moving any pixel conversion. Use
   `tests/cifdrv-parity.cmd` against a clean reference snapshot. Include
   masked, non-square and multi-level sidecars. Keep engine-dependent
   texture naming and palette policy in their adapters.
2. Extract a pure conversion or tiling routine only when two callers need
   identical semantics. Compare every output byte to the existing path,
   including the MMX and scalar variants where applicable.
3. Treat the display device and cache as a separate migration. Preserve
   existing surface restoration, per-frame pitch, viewport changes,
   pending releases, precache policy and tile order. Compare the same
   Windows 98 workloads in isolated guests and repeat on a real board
   before replacing the UE1 backend. A GLQuake adapter can use the same
   C submission boundary with its own geometry and lightmap code.

Keep raw frames and logs. A real-time flyby advances differently between
runs. Compare a stationary view as well as counter traces and source data.
Use a deterministic Quake II timedemo with capture disabled for timings.
