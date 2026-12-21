# Rendering reference

The [integration guide](INTEGRATION.md) covers device setup and frame
submission. [cifcore.h](include/cifcore.h) defines the types and flags.

The application owns the window, callback, geometry and texture data.
CIFCore owns the fullscreen mode, surfaces and texture registrations.
`CIF_GetStats` and `CIF_GetIndexedStats` return live device data. Copy
any values you need before closing the device.

## Frame submission

Submit triangle lists in multiples of three. Keep input arrays and all
referenced data valid until the call returns. Use screen pixels for x and y,
Z from 0 to 65535, and floating-point RGBA from 0 to 255. For perspective
texturing supply `w = 1 / distance`, `s = u * w` and `t = v * w`.
Use `w = 1` for 2D. The device sets perspective correction on depth passes.
`CIF_PERSPECTIVE` alone does not switch it per batch. Submission temporarily
uses 53-bit x87 precision and nearest rounding, then restores both settings.

| Task | Call |
|---|---|
| Present untextured geometry | `CIF_Present` clears with a `0xRRGGBB` color and presents the back buffer. |
| Capture a frame | `CIF_PresentCapture` copies the rendered surface before presentation. Supply width times height 16-bit words. With a capture buffer, optional `is565` receives 1 for RGB565 or 0 for RGB555. |
| Present a list of batches | `CIF_PresentBatches` clears color, clears depth if any batch uses `CIF_DEPTH`, draws in order and presents once. |
| Draw one pass | `CIF_SubmitBatches` accepts the actions below. Capture reads the selected surface after rendering and before any flip. |

For a multi-pass frame, start with `CIF_CLEAR_COLOR | CIF_CLEAR_DEPTH`,
use zero actions to continue on the back buffer, then pass `CIF_FLIP` on
the last submission. Omit the depth clear for a color-only frame.
`CIF_FRONT` selects the primary surface for drawing. A flip still presents
the back buffer.

## Framebuffer transfers

Between passes, use `CIF_Transfer565` for a rectangle
inside the display. Set `back` to 1 for back or 0 for front and `write`
to 1 for upload or 0 for readback. Point at the first logical row. The
signed byte pitch must be even and cover at least two bytes per pixel.
The device converts RGB555 displays to and from RGB565.
For example, to read a 16 by 16 region at (32, 48) from the back buffer,
supply an array of 256 words and a row pitch of 32 bytes.

```c
unsigned short patch[16 * 16];
if (!CIF_Transfer565(device, 1, 0, 32, 48, 16, 16, patch, 32)) return 0;
```

## Depth and blending

Set `CIF_DEPTH` for a less-than-or-equal test and add `CIF_WRITE_DEPTH`
to update Z. Use `CIF_EQUAL` for an equal-depth overlay. To reset a
viewport inset, draw two triangles covering it at Z 65535 with
`CIF_DEPTH | CIF_WRITE_DEPTH | CIF_DEPTH_ALWAYS`. This also draws color.
A first bind, restored surface or changed draw pitch forces a clear.
DirectDraw fills the visible rows and the CPU fills gaps exposed by
CIF's pitch. A rejected fill or stale sample selects CPU clears until close.

Each batch selects a blend mode. In the table, S is the incoming color,
D is the current framebuffer color and A is source alpha divided by 255.
Blending affects color independently of depth writes.

| Mode | Result per channel | Example |
|---|---|---|
| `CIF_OPAQUE` | S | Solid wall |
| `CIF_ALPHA` | `S * A + D * (1 - A)` | Tinted glass |
| `CIF_MULTIPLY` | `S * D`, with colors normalized to 0 through 1 | Lightmap |
| `CIF_ADD` | S + D | Glow |
| `CIF_ALPHA_ADD` | `S * A + D` | Fading spark |

## Display and fog

For fog, check `CIF_SetFogColor` succeeds, then use `CIF_FOG` on opaque
batches with vertex alpha as visibility. Keep alpha blending separate.
`CIF_SetDither` accepts 0, 1 or -1 for the default (on for untextured
passes) when supported. `CIF_SetGammaCurve` takes 256 bytes indexing the
original display ramp. It can fail if gamma control is unavailable.
Pass null to restore the ramp. Close also attempts restoration. Gamma
does not affect readbacks.

## Texture ownership

With no texture and `page = -1`, a batch uses vertex color. For textures,
choose one of the following sources. Use a nonzero revision and change it
after editing any pixels, indices or palette. Retain CPU backing for later
submissions after eviction or surface loss.

* **Pages**. Set `texture` to null and `page` to 0, 1 or 2. Supply a
  `CIF_Page` array indexed by slot. Each populated slot uses a tightly
  packed 512 by 512 ARGB1555 image and 512 KiB of video memory. Slots
  persist until close. With masking, RGB555 uses alpha and RGB565
  reserves black for transparency.
* **Standalone maps**. Set `page = -1` and point `texture` at a
  `CIF_Texture`. Assign a stable ID from 1 through 4096 and power-of-two
  dimensions up to 1024 per side. Use one record, format and clamp
  setting per ID within a pass. Call `CIF_FreeTextures`
  before reusing IDs. It releases standalone maps and leaves pages intact.
* **Indexed maps**. Follow the standalone rules with `CIF_MAP_CI8` and
  `&map.base` from a `CIF_IndexedTexture`. Set `base.vq` to null. Supply
  one byte per pixel and 256 `0x00RRGGBB` entries. Remap the transparent
  index to zero for `CIF_MASKED`. Identical palettes share a registration.
  Missing CI8 support selects ARGB1555 expansion. A rejected palette or
  map triggers a retry in that format and disables native CI8 until close.

Standalone 16-bit rows are tightly packed. By default CIFCore converts
ARGB1555 to the display format. Select one of `CIF_MAP_565`, `CIF_MAP_1555`
or `CIF_MAP_4444` to preserve the input format. Clamp flags require driver
support. See [the batch declarations](include/cifcore.h) for blend modes.

## Vector-quantized textures

For a [decoded VQT file](VQT.md), set
`CIF_Texture.vq` to the decoded record and supply matching dimensions
and ARGB1555 fallback pixels in `texels`. Keep the record, file bytes
and fallback pixels valid through submission. The renderer uses the
base level only. If palette or map registration fails, CIFCore retries
with RGB and disables VQ until the device closes.

## Troubleshooting

| Symptom | Check |
|---|---|
| Open fails | Check the log for the failed DLL, export, mode or surface. Use a supported 16-bit exclusive fullscreen mode with the ATI CIF driver. |
| Frame fails after focus loss | Resume when active and redraw the entire frame. Submission attempts surface restoration. Previous pass contents may be gone. |
| Blit tears or stops | Blocking Flip is the default. `CIF_SetBlitPresent(device, 1)` copies the back buffer and can tear. Unsupported blits fall back to Flip immediately and on later frames. Other errors fail the frame. |
| Texture detail drops | Compare `visibleBytes`, `usedBytes` and `arenaBytes`. The cache evicts old registrations, repacks fragmented space and can reduce large visible maps. A new page can force an arena rebuild. Check `reduced`, `evictions` and `mapUploads` across submissions. |
| Palette memory appears missing | `mapBytes` counts uploaded map payloads, excluding pages and palettes. Check `vqResident`, `vqFallbacks` and `CIF_GetIndexedStats` separately. |
