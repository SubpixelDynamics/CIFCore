# Building a renderer with CIFCore

The [example renderer](examples/scene.c) draws a checkerboard wall behind
an orange pillar. A shadow darkens part of the wall. A translucent blue
pane sits between the wall and the pillar. The pillar stays bright orange
even though the renderer draws it first.

## Build and run

[Build CIFCore](README.md#build-and-test), then run this command from the
repository root in the same command prompt.

```bat
examples\build.cmd
```

The script links two versions of the example. On a machine with an ATI
3D CIF driver, hardware depth buffering and a 400 by 300 16-bit fullscreen
mode, run `build\renderer_MT.exe`. Press Escape to close it.
The `/MD` version is `build\renderer_MD.exe`.

## Window and device

Use [window.c](examples/window.c) as the entry point for a standalone
application. If you already have a window, keep your message loop and
call `CIF_Open(window, 400, 300, report)` once on the window thread.
Pass a valid HWND and a callback with the signature
`void report(const char *message)`. Copy any messages you want to retain.

Check for a null device before drawing. Call `init_scene()` once before
the first frame and `draw_scene(device)` while the window is active.
Keep the window and callback alive until you call `CIF_Close(device)`.
Only one device can be open at a time.

## Geometry and textures

Start with the geometry visible to the camera. Transform and clip it in
your application, then emit a list of triangles in screen coordinates.
The example starts with rectangles that already fit the viewport.
Its `quad` helper emits corners 0, 1, 2 followed by 0, 2, 3.

For each vertex, set x and y in pixels from the upper left. Set the
color and alpha components in the range 0 to 255. The example uses
`w = 1` throughout. A texture coordinate of (0, 0) selects the top left
and (1, 1) spans the full image. For projected geometry, supply
`w = 1 / distance`, `s = u * w` and `t = v * w`.

The wall uses a 64 by 64 ARGB1555 image. Generate it once and keep it
available for uploads. Both colors have the high bit set for opaque pixels.

```c
static unsigned short pixels[64 * 64];
static CIF_Texture wall = { pixels, 1, 1, 64, 64, 0 };
```

The first 1 is the texture ID. The second is its revision. Keep both
stable while the image stays the same. To edit a pixel, update the CPU
copy and advance the revision before submitting the next frame.

```c
pixels[12 * 64 + 20] = 0xfc00;
++wall.revision;
```

Set the batch's `texture` to `&wall` and its `page` to -1. To draw a
solid color, keep `page = -1` and set `texture` to null. Group adjacent
triangles that share a texture, blend mode and flags. Set `count` to
the number of vertices. Keep all arrays valid until submission returns.

## Drawing in passes

The three calls below come from [draw_scene](examples/scene.c).
Each pass draws into the same back buffer. Clear once before drawing
and present once after the final pass.

| Pass | Geometry | Z | Depth test | Writes depth | Blend |
|---|---|---:|---|---|---|
| 1 | Pillar | 10000 | Less than or equal | Yes | Opaque |
| 1 | Wall | 50000 | Less than or equal | Yes | Opaque |
| 2 | Shadow | 50000 | Equal | No | Multiply |
| 3 | Glass | 30000 | Less than or equal | No | Source alpha |

### Opaque surfaces

Set `CIF_DEPTH | CIF_WRITE_DEPTH` on both opaque batches. Clear depth
to 65535 and color to dark blue before drawing them.

```c
if (!CIF_SubmitBatches(device, 0x101428, 0, opaque, 2, 0, 0,
                       CIF_CLEAR_COLOR | CIF_CLEAR_DEPTH)) return 0;
```

The pillar writes 10000 to the depth buffer. The wall's 50000 fails
the depth test at those pixels. Everywhere else on the wall, 50000
passes against the clear value.

### Shadow

Draw a gray strip at the wall's depth. Multiply the existing color by
the strip's intensity (128 out of 255). Pass zero actions to preserve
both buffers.

```c
shadow.flags = CIF_DEPTH | CIF_EQUAL;
shadow.blend = CIF_MULTIPLY;
if (!CIF_SubmitBatches(device, 0, 0, &shadow, 1, 0, 0, 0)) return 0;
```

The strip darkens the wall by about half. It leaves the pillar unchanged
because 10000 differs from 50000. For a textured lightmap, reuse the
surface's projected positions and Z values, then supply the lightmap's
texture and coordinates.

### Translucent surfaces

Draw the glass with vertex alpha 112. Leave depth writes off and keep
the depth test on. For several translucent surfaces, draw them from
back to front.

```c
pane.flags = CIF_DEPTH;
pane.blend = CIF_ALPHA;
return CIF_SubmitBatches(device, 0, 0, &pane, 1, 0, 0, CIF_FLIP);
```

The pane contributes about 44 percent of the color over the wall.
The pillar blocks it. If the pane covers the pillar, check that the
first pass wrote depth and that later passes did not clear it.

## Submitting a complete frame

If all the batches are ready together, submit them in one call. Replace
the three submissions with the following code after constructing the
four batches. Declare `CIF_Batch frame[4];` at the start of the function.

```c
frame[0] = opaque[0];
frame[1] = opaque[1];
frame[2] = shadow;
frame[3] = pane;
return CIF_PresentBatches(device, 0x101428, 0, frame, 4, 0, 0);
```

Use separate submissions if you need to [read or write framebuffer
pixels](RENDERING.md#framebuffer-transfers) between passes. If a pass
fails, stop drawing that frame. The example exits on failure. An
application recovering from focus loss can restart at the first pass
when the window becomes active again.
