#pragma once
#include "../mod_api/CharacterService.h"
#include "../ExtendedGripMath.h"
#include <array>
#include <cmath>
#include <limits>
namespace gta2k::rig {
using Matrix=Re3CharacterMatrix;
using Vector=Re3CharacterVector;
inline Vector operator+(Vector a,Vector b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vector operator-(Vector a,Vector b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vector operator*(Vector a,float s){return {a.x*s,a.y*s,a.z*s};}
inline extended::GripVector Array(Vector a){return {a.x,a.y,a.z};}
inline Vector Point(extended::GripVector a){return {a[0],a[1],a[2]};}
inline Vector Direction(const Matrix& m,Vector v){return m.right*v.x+m.up*v.y+m.at*v.z;}
inline Vector Transform(const Matrix& m,Vector v){return Direction(m,v)+m.position;}
inline bool Finite(const Matrix& m){
    for(const auto v:{m.right,m.up,m.at,m.position})if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
    return true;
}
// Same composition order as the pinned rw::Matrix::mult(a,b): b acts on a.
inline Matrix Mul(const Matrix& a,const Matrix& b){return {Direction(b,a.right),Direction(b,a.up),Direction(b,a.at),Transform(b,a.position)};}
inline Matrix Inverse(const Matrix& m){
    const auto a=Array(m.right),b=Array(m.up),c=Array(m.at);
    auto row0=extended::Cross(b,c),row1=extended::Cross(c,a),row2=extended::Cross(a,b);
    const auto determinant=extended::Dot(a,row0);
    if(!std::isfinite(determinant)||std::abs(determinant)<1.e-9f){Matrix invalid{};invalid.right.x=std::numeric_limits<float>::quiet_NaN();return invalid;}
    row0=extended::Scale(row0,1/determinant);row1=extended::Scale(row1,1/determinant);row2=extended::Scale(row2,1/determinant);
    Matrix result{{row0[0],row1[0],row2[0]},{row0[1],row1[1],row2[1]},{row0[2],row1[2],row2[2]},{}};
    result.position=Direction(result,m.position*-1.f);return result;
}
inline Matrix Rotation(const std::array<float,4>& q){
    const auto x=q[0],y=q[1],z=q[2],w=q[3];
    return {{1-2*(y*y+z*z),2*(x*y+w*z),2*(x*z-w*y)},
            {2*(x*y-w*z),1-2*(x*x+z*z),2*(y*z+w*x)},
            {2*(x*z+w*y),2*(y*z-w*x),1-2*(x*x+y*y)},{}};
}
}
