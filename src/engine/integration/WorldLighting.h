#pragma once
#include "ModData.h"

namespace WorldLighting {
struct Occlusion {
    float radius, strength;
};
inline const Occlusion& Ambient()
{
    static const auto settings=[] {
        Occlusion a{};
        for (const auto& row:ModData::Rows("world"))
            if (row.size()==3 && row[0]=="occlusion" &&
                ModData::Number(row[1],a.radius) && a.radius>0 && a.radius<=100 &&
                ModData::Number(row[2],a.strength) && a.strength>0 && a.strength<=100)
                return a;
        return Occlusion{};
    }();
    return settings;
}

struct Flash {
    int vehicleMs, otherMs;
    float fadeMs, range, elevation, radius, red, green, blue;
    float Power(bool vehicle, int remaining, float distance2) const
    {
        if (fadeMs<=0 || distance2>=range*range) return 0.f;
        const float elapsed=float(vehicle ? vehicleMs : otherMs)-float(remaining);
        if (elapsed<=0) return 1.f;
        if (elapsed>=fadeMs) return 0.f;
        const float fade=1.f-elapsed/fadeMs;
        return fade*fade;
    }
};
inline const Flash& Explosion()
{
    static const auto settings=[] {
        Flash f{};
        for (const auto& r:ModData::Rows("world"))
            if (r.size()==10 && r[0]=="explosion-light" &&
                ModData::Integer(r[1],f.vehicleMs) && f.vehicleMs>0 && f.vehicleMs<=60000 &&
                ModData::Integer(r[2],f.otherMs) && f.otherMs>0 && f.otherMs<=60000 &&
                ModData::Number(r[3],f.fadeMs) && f.fadeMs>0 && f.fadeMs<=60000 &&
                ModData::Number(r[4],f.range) && f.range>0 && f.range<=10000 &&
                ModData::Number(r[5],f.elevation) && std::abs(f.elevation)<=100 &&
                ModData::Number(r[6],f.radius) && f.radius>0 && f.radius<=1000 &&
                ModData::Number(r[7],f.red) && f.red>=0 && f.red<=1 &&
                ModData::Number(r[8],f.green) && f.green>=0 && f.green<=1 &&
                ModData::Number(r[9],f.blue) && f.blue>=0 && f.blue<=1)
                return f;
        return Flash{};
    }();
    return settings;
}
}
