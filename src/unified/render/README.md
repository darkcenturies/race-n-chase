# Shared Vulkan presentation

The unified player can request an explicit Vulkan layer for this launch only.
An unmodified profile needs no layer. The same DLL can count completed present
calls, pace submissions, filter redundant binds, or process color in a compute
pass. It does not install system Vulkan settings.

## Visual controls

The optional renderer settings file uses the following neutral values.

```ini
[vulkan]
grade=1,1,0
glow=0,1
reuse_binds=0
```

- `grade` sets saturation and contrast from 0 to 2, followed by brightness
  from −1 to 1. Contrast pivots about half intensity.
- `glow` sets gain and glow saturation from 0 to 2. A gain of zero skips
  glow. The composition uses the PixelGFX saturation and highlight roll-off
  approach. A screen-space neighborhood estimates glow because a presentation
  layer has no separate emissive scene texture.
- `reuse_binds` selects the optional command-state filter.

These controls affect the complete presented frame, including interface
elements. The active pass uses two disjoint planes in a device-local storage
buffer per swapchain image. The source remains immutable during dispatch.
This costs eight bytes per pixel per image, in addition to the swapchain.
A neutral grade with zero glow allocates no image processing resources.

The layer handles ordinary single-layer, single-swapchain presents of 8-bit
RGBA or BGRA surfaces in the nonlinear sRGB color space. Unsupported formats,
missing transfer capabilities and queues without compute support pass through.
When a filter is active the command buffer waits on the original render
semaphores and the present waits on a binary semaphore owned by that image.
The renderer does not wait for the queue to become idle on each frame.

## Verification

The optional environment variable `RNC_RENDER_LOG` selects a diagnostic file.
At device shutdown, `presents` counts successful or suboptimal submissions,
`processed` counts postprocess submissions and each bind counter reports
skipped requests over observed requests. Binds are process-wide. The frame
notification is a Win32 counting semaphore. Presentation calls do not measure
monitor refresh.

The render tests cover settings and the loader/notification contract using a
mock downstream implementation. A real graphics test still needs a compatible
Vulkan driver. To regenerate the embedded SPIR-V from this directory, use
Khronos glslang 16.1.0 and run

```powershell
glslang -V -S comp Grade.comp --vn rncShader -o Grade.inc
```

The pinned [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers/tree/v1.3.290)
supply loader interface declarations at build time.
