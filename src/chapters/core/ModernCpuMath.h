#pragma once
#include <xmmintrin.h>

// Three-component vector and affine operations for the x64 chapter builds.
// See ModernCore by Softik Inquisitor, 2026, CC BY-NC-SA 4.0, src/sim,
// https://github.com/xKumorio/ModernCore/tree/16f810b83e203f3a2bbe924ad970578c505693e6
// and reSA modern.h. Use chapter accessors, preserve the native arithmetic
// order and never read or write a fourth float (matrix flags / packed XYZ).
namespace rnc_cpu {
// Four independent plane tests. Keep the chapter's dot-product order, and
// pass degenerate or unordered results through to its original narrow phase.
// Read live planes on each query, including the middle of edited meshes.
template<class V, class P, class Offset>
inline unsigned separatedPlanes(const V& from, const V& to, const P* planes, Offset offset) {
    V a,b,c,d;
    planes[0].GetNormal(a);
    planes[1].GetNormal(b);
    planes[2].GetNormal(c);
    planes[3].GetNormal(d);
    const __m128 x=_mm_setr_ps(a.x,b.x,c.x,d.x);
    const __m128 y=_mm_setr_ps(a.y,b.y,c.y,d.y);
    const __m128 z=_mm_setr_ps(a.z,b.z,c.z,d.z);
    const __m128 h=_mm_setr_ps(offset(planes[0]),offset(planes[1]),offset(planes[2]),offset(planes[3]));
    const __m128 start=_mm_sub_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(x,_mm_set1_ps(from.x)),
        _mm_mul_ps(y,_mm_set1_ps(from.y))), _mm_mul_ps(z,_mm_set1_ps(from.z))),h);
    const __m128 end=_mm_sub_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(x,_mm_set1_ps(to.x)),
        _mm_mul_ps(y,_mm_set1_ps(to.y))), _mm_mul_ps(z,_mm_set1_ps(to.z))),h);
    return _mm_movemask_ps(_mm_cmpgt_ps(_mm_mul_ps(start,end),_mm_setzero_ps()));
}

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

// Keep native trigonometry and hemisphere selection. The weighted sum is
// common to both quaternion layouts and permits either operand as output.
template<class Q>
inline void blendQuaternion(Q& result, const Q& start, const Q& end, float a, float b) {
    const __m128 first = _mm_setr_ps(start.x, start.y, start.z, start.w);
    const __m128 last = _mm_setr_ps(end.x, end.y, end.z, end.w);
    float xyzw[4];
    _mm_storeu_ps(xyzw, _mm_add_ps(_mm_mul_ps(_mm_set1_ps(a), first),
                                    _mm_mul_ps(_mm_set1_ps(b), last)));
    result.x = xyzw[0];
    result.y = xyzw[1];
    result.z = xyzw[2];
    result.w = xyzw[3];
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

// Each lane is one dot product. The sphere/triangle and line/sphere tests
// share this without changing their different tangent and entry-root rules.
struct FourDots {
    float value[4];
};
template<class V>
inline FourDots dots(const V& a, const V& b, const V& c, const V& d,
                     const V& e, const V& f, const V& g, const V& h) {
    const auto x = _mm_mul_ps(_mm_setr_ps(a.x, c.x, e.x, g.x), _mm_setr_ps(b.x, d.x, f.x, h.x));
    const auto y = _mm_mul_ps(_mm_setr_ps(a.y, c.y, e.y, g.y), _mm_setr_ps(b.y, d.y, f.y, h.y));
    const auto z = _mm_mul_ps(_mm_setr_ps(a.z, c.z, e.z, g.z), _mm_setr_ps(b.z, d.z, f.z, h.z));
    FourDots out;
    _mm_storeu_ps(out.value, _mm_add_ps(_mm_add_ps(x, y), z));
    return out;
}

template<class V> inline float lengthSquared(const V& v) {
    const auto xyz = lanes(v);
    const auto sq = _mm_mul_ps(xyz, xyz);
    const auto xy = _mm_add_ss(sq, _mm_shuffle_ps(sq, sq, _MM_SHUFFLE(1,1,1,1)));
    return _mm_cvtss_f32(_mm_add_ss(xy, _mm_movehl_ps(sq, sq)));
}

// Conservative fast rejection as in ModernCore's HkProcessSpherePair.
// Near contact still uses the chapter's exact normal, depth and material code.
inline bool separated(float distanceSquared, float a, float b, float closestSquared) {
    if (closestSquared <= 0.f) return true;
    const float limit = (a + b) * 1.00002f + 0.0001f;
    return distanceSquared > limit * limit && a >= 0.f && b >= 0.f;
}

struct Rows {
    __m128 x, y, z;
    template<class M> explicit Rows(const M& m) {
        x = lanes(m.GetRight());
        y = lanes(m.GetForward());
        z = lanes(m.GetUp());
        __m128 pad = _mm_setzero_ps();
        _MM_TRANSPOSE4_PS(x, y, z, pad);
    }

    template<class V> __m128 multiply(const V& v, bool accumulate) const {
        auto first = _mm_mul_ps(x, _mm_set1_ps(v.x));
        if (accumulate) first = _mm_add_ps(_mm_setzero_ps(), first);
        const auto second = _mm_mul_ps(y, _mm_set1_ps(v.y));
        const auto third = _mm_mul_ps(z, _mm_set1_ps(v.z));
        return _mm_add_ps(_mm_add_ps(first, second), third);
    }
};

// Transpose an orthonormal basis and negate its product with the original
// translation. Preserve the native zero accumulator (including signed zero).
template<class M, class V>
inline void invert(M& out, V& translation, const M& in, const V& position) {
    const Rows rows(in);
    const auto t = rows.multiply(position, true);
    out.GetRight() = vector<V>(rows.x);
    out.GetForward() = vector<V>(rows.y);
    out.GetUp() = vector<V>(rows.z);
    translation = vector<V>(_mm_xor_ps(t, _mm_set1_ps(-0.0f)));
}
}
