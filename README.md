# CIFCore

CIFCore is a rendering backend for game engines and graphics API wrappers
that target ATI 3D CIF hardware on 32-bit Windows. It packages DirectDraw
display management and ATI 3D CIF rendering in a static library with a C API.

Your application decides what to draw and in what order. It transforms
and clips geometry, then groups screen-space triangles into batches by
texture, blending and depth settings. For example, a frame can contain
textured scenery, a lightmap pass, translucent effects and a 2D overlay.

CIFCore opens a 16-bit fullscreen display, caches textures in video
memory, manages the depth buffer, applies each batch's settings and
presents the finished frame. It also restores lost DirectDraw surfaces.

[Build the example renderer](INTEGRATION.md) to draw a textured wall, a shadow
and a translucent pane using depth tests and blending.

* **Submit a complete frame** with [`CIF_PresentBatches`](RENDERING.md#frame-submission) when all batches are ready to draw.
* **Build a frame in passes** with [`CIF_SubmitBatches`](INTEGRATION.md#drawing-in-passes) when you need to preserve depth or read and write framebuffer pixels between draws.
* **Decode VQT textures** with [`CIF_DecodeVQT`](VQT.md) independently of the renderer, without opening a window or loading a graphics driver.

## Build and test

If you have a prebuilt CIFCore ZIP, extract it and [link your application](#link-your-application).
The following steps build the libraries from source.

The build uses Visual C++ 6.0 SP6 for x86, its DirectDraw header and
`ati3dcif.h` from the ATI 3D Rage Pro SDK 4.1. The tests run without
ATI hardware.

Open Windows Command Prompt in the repository root. Set `CIFSDK` to
the directory containing `ati3dcif.h`. Set `CIFVSDIR` to a directory
containing a batch file named `activate.cmd` that configures the compiler.

If you already have an activation script, use its directory. Otherwise,
create a directory such as `C:\tools\vc6-env` and save the following as
`activate.cmd` there. Replace the first path with the directory containing
your `VC98` and `Common` folders.

```bat
@echo off
set "VC6ROOT=C:\Program Files (x86)\Microsoft Visual Studio"
set "PATH=%VC6ROOT%\VC98\Bin;%VC6ROOT%\Common\MSDev98\Bin;%PATH%"
set "INCLUDE=%VC6ROOT%\VC98\Include"
set "LIB=%VC6ROOT%\VC98\Lib"
exit /b 0
```

Adjust both paths below and run the tests.

```bat
set "CIFVSDIR=C:\tools\vc6-env"
set "CIFSDK=C:\sdk\ragesdk\include"
test.cmd
```

`test.cmd` builds both libraries. For each one, it runs the
[VQT reader tests](tests/vqt.c) and [simulated depth tests](tests/depth.c).
Each test prints a line ending in `OK`. Expect four such lines and exit
code zero. To build without running tests, run `build.cmd` instead.

## Link your application

Both static libraries contain the **full renderer and the VQT reader**.
The only difference is how they link the Microsoft C runtime. Add
`include` to your compiler's include path and link exactly one library
using the same runtime option as your application.

| Application compiler option | Microsoft C runtime | CIFCore static library |
|---|---|---|
| `/MT` | Linked statically | `build\CIFCore_MT.lib` |
| `/MD` | Loaded from a DLL | `build\CIFCore_MD.lib` |

**Rendering, with or without VQT textures.** Include `cifcore.h` and
also link `kernel32.lib`, `user32.lib` and `version.lib`. At runtime,
the renderer loads `ddraw.dll` and the ATI driver's `ati3dcif.dll`.

**[VQT reader](VQT.md) only.** Include `cifvq.h` and link the library
selected above. The reader occupies a separate object file, so the
linker can omit the renderer. You don't need to add the rendering
libraries or install a graphics driver to decode VQT files.
