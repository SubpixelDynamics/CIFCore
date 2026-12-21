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

## Ordered Glide submissions

Both Quake2-CIF and Glide2-CIF link the VC6 static-runtime archive
`build\CIFCore_MT.lib`. Both build scripts default to the sibling
checkout and accept an absolute `CIFCORE` override. Run the two builds
sequentially when sharing the same archive output directory.

Quake II M10 was originally measured with CIFCore `30c77d1`. Its
padded Z clear and optional blit remain part of the shared device.
For host regression checks, run `test.cmd` in CIFCore and Quake2-CIF,
then `native.cmd` in Glide2-CIF with the same checkout. The latter
checks a preserved depth sample across passes followed by a full
frame clear, blit and fallback to flipping.

Glide2-CIF uses the same device as the Quake II adapter. The wrapper
decodes Glide calls, owns texture memory and palette revisions, clips
geometry, orders draws, and decides when to flush. A caller may use
`CIF_SubmitBatches` to issue multiple passes with explicit colour clear,
depth clear, front-buffer selection and flip flags. Pass zero actions to
continue drawing on the back buffer without clearing or presenting.
`CIF_PresentBatches` retains its original single-pass defaults.

Use `CIF_Transfer565` between completed submissions for rectangular
readback or writes. The pitch is in bytes and may be negative. The pointer
addresses the first logical row. The API converts between the display
format and packed 565. `CIF_SetGammaCurve` is optional, applies to the
primary display, and restores the original ramp on close. Readbacks
contain the original framebuffer values.

For standalone maps, set one explicit format flag on the batch to retain
native RGB565, ARGB1555, ARGB4444 or CI8 pixels. The default consumes
ARGB1555 as before. CI8 requires `CIF_IndexedTexture` with 256 resolved
colours and a byte per pixel. Supply the address of its base member.
Masked CI8 expects the transparent index at zero. Remapping a game's
colour key is the caller's responsibility. Keep pixels and palette
alive through submission and change the revision if either changes.
Keep format and clamp flags consistent for a given ID within a pass.
The cache shares identical palettes and falls back to 1555 if CI8
registration fails. `CIF_GetIndexedStats` reports residency and fallback
counts separately from VQ.

Use `CIF_SetFogColor` before submitting batches marked `CIF_FOG`.
The alpha field carries visibility from zero through 255 for those
opaque draws. Keep alpha-blended effects separate. The wrapper owns
Glide-specific choices such as the optional second sky pass.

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
