#pragma once
#include <stdint.h>
#include <string.h>

// Validate in element units before any narrowing, alignment or buffer offset.
// A byte count is a property of the upload, never inferred from a later draw.
namespace rnc_draw {
inline bool inside(uint64_t bytes, uint32_t element, uint64_t first, uint64_t count) {
    if (!element) return false;
    const uint64_t capacity=bytes/element;
    return first<=capacity && count<=capacity-first;
}
inline bool mesh(uint32_t vertexBytes, uint32_t indexBytes, uint32_t stride,
                 uint32_t vertices, uint32_t indices) {
    return vertices && inside(vertexBytes,stride,0,vertices) && inside(indexBytes,2,0,indices);
}
inline bool indexRange(uint32_t count, const void* indices, uint32_t elements) {
    if (!elements) return true;
    if (!indices || !count || !inside(INT32_MAX,2,0,elements)) return false;
    if (count>UINT16_MAX) return true;
    const auto* bytes=static_cast<const unsigned char*>(indices);
    for (uint32_t i=0; i<elements; ++i) {
        uint16_t value;
        memcpy(&value,bytes+2*i,sizeof(value));
        if (value>=count) return false;
    }
    return true;
}
inline bool immediate(const void* vertices, uint32_t count, uint32_t stride,
                      const void* indices, uint32_t elements) {
    return vertices && mesh(INT32_MAX,INT32_MAX,stride,count,elements) && indexRange(count,indices,elements);
}
inline bool index(int32_t count, int32_t i) { return i>=0 && i<count; }
}
