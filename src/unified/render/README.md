# Shared Vulkan presentation

The unified player can request an explicit Vulkan layer for this launch only.
An unmodified profile needs no layer. The DLL can count completed present
calls, pace submissions and filter redundant binds. It passes through the
application's original image and wait semaphores unchanged.

The profile's render.ini can enable two independent options under `[vulkan]`.
`reuse_binds=1` filters duplicate state changes. `batch=1` combines adjacent
single-instance triangle-list draws with contiguous ranges and compatible
state. The layer flushes pending work at intervening commands. Unsupported
API versions, extensions, queries or shader features prevent merging.
No objects are removed, sorted or carried into the next frame.

The optional environment variable `RNC_RENDER_LOG` selects a diagnostic file.
At device shutdown, `presents` counts successful or suboptimal submissions
and each bind counter reports skipped requests over observed requests.
`draws_seen` counts direct draw requests, `draws_eligible` counts candidates
and `draws_merged` counts eliminated calls. A candidate might have no
compatible neighbour. These counts do not measure elapsed time.
Binds are process-wide. The frame notification uses a Win32 counting
semaphore. Presentation calls do not measure monitor refresh.

The tests cover the loader and notification contract using a mock downstream
implementation. The pinned [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers/tree/v1.3.290)
supply loader interface declarations at build time.
