#pragma once
// The pinned standalone Vulkan headers annotate ELF visibility. On Windows
// these APIs are internal to the statically linked renderer.
#ifndef __attribute__
#define __attribute__(x)
#endif
