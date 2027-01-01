#pragma once
#include <xmmintrin.h>

// Three-component vector and affine operations for the x64 chapter builds.
// See ModernCore by Softik Inquisitor, 2026, CC BY-NC-SA 4.0, src/sim,
// https://github.com/xKumorio/ModernCore/tree/16f810b83e203f3a2bbe924ad970578c505693e6
// and reSA modern.h. Use chapter accessors, preserve the native arithmetic
// order and never read or write a fourth float (matrix flags / packed XYZ).
namespace rnc_cpu {
template<class V> inline __m128 lanes(const V& point) {
    return _mm_setr_ps(point.x, point.y, point.z, 0.f);
}

template<class V> inline V vector(__m128 values) {
    float out[4];
    _mm_storeu_ps(out, values);
    return V(out[0], out[1], out[2]);
}

template<class V> inline V cross(const V& a, const V& b) {
    const __m128 ayzx = _mm_setr_ps(a.y, a.z, a.x, 0.f);
    const __m128 azxy = _mm_setr_ps(a.z, a.x, a.y, 0.f);
    const __m128 byzx = _mm_setr_ps(b.y, b.z, b.x, 0.f);
    const __m128 bzxy = _mm_setr_ps(b.z, b.x, b.y, 0.f);
    return vector<V>(_mm_sub_ps(_mm_mul_ps(ayzx, bzxy), _mm_mul_ps(azxy, byzx)));
}

template<class M, class V> inline __m128 transform(const M& matrix, const V& v) {
    const __m128 x = _mm_mul_ps(lanes(matrix.GetRight()), _mm_set1_ps(v.x));
    const __m128 y = _mm_mul_ps(lanes(matrix.GetForward()), _mm_set1_ps(v.y));
    const __m128 z = _mm_mul_ps(lanes(matrix.GetUp()), _mm_set1_ps(v.z));
    return _mm_add_ps(_mm_add_ps(x, y), z);
}

template<class M, class V> inline V point(const M& matrix, const V& translation, const V& v) {
    return vector<V>(_mm_add_ps(rnc_cpu::transform(matrix, v), lanes(translation)));
}

template<class M, class V>
inline void compose(M& out, V& position, const M& a, const V& origin, const M& b, const V& offset) {
    out.GetRight() = vector<V>(rnc_cpu::transform(a, b.GetRight()));
    out.GetForward() = vector<V>(rnc_cpu::transform(a, b.GetForward()));
    out.GetUp() = vector<V>(rnc_cpu::transform(a, b.GetUp()));
    position = point(a, origin, offset);
}
}
