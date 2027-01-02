#pragma once
#include "Motion.h"

// Copy only the position and axes. No matrix or pool address outlives this call.
namespace rnc_motion {
template<class Vector>
inline RncMotionVector read(const Vector& v)
{
    RncMotionVector point = {v.x, v.y, v.z};
    return point;
}

template<class Vector>
inline RncMotionFrame frame(const Vector& r, const Vector& f, const Vector& u, const Vector& pos)
{
    RncMotionFrame m = {read(r), read(f), read(u), read(pos)};
    return m;
}

template<class Matrix>
inline RncMotionFrame model(const Matrix& m)
{
    return frame(m.right, m.up, m.at, m.pos);
}

template<class Vector>
inline bool follow(Vector& out, const Vector& from, const Vector& to, const RncMotionFrame& last,
                   const RncMotionFrame& next, const RncMotionFrame& displayed, float alpha)
{
    RncMotionVector p;
    if (!RncMotionAttached(&p, read(from), read(to), &last, &next, &displayed, alpha)) return false;
    out.x = p.x;
    out.y = p.y;
    out.z = p.z;
    return true;
}
}
