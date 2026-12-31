#pragma once
#include <vector>
#include <cmath>
#include "ModelInfo.h"
#include "WeaponInfo.h"

namespace BetaHud {
// Draw the equipped model once at a higher resolution, then reduce it to
// the same 64-pixel ink and transparent border as the other Beta icons.
struct RewardArt {
    struct View { float pitch, yaw, elevation, roll, width, x, y; };
    static constexpr int samples = 4, side = 64*samples;
    struct Vertex { float x,y,z,light,u,v; };
    struct Sample { float depth = -1000.f, light = 0.f; };
    std::vector<Vertex> points;
    std::vector<Sample> surface;

    static void turn(float &x,float &y,float angle) {
        const float c=cosf(angle),s=sinf(angle),t=x*c-y*s;
        y=x*s+y*c;
        x=t;
    }
    static void orient(float &x,float &y,float &z,const View& view) {
        turn(x,z,view.pitch);
        turn(x,y,-view.yaw);
        turn(y,z,view.elevation);
        turn(x,z,view.roll);
    }
    void add(float x,float y,float z,float nx,float ny,float nz,float u,float v,const View& view) {
        orient(x,y,z,view);
        orient(nx,ny,nz,view);
        const float len = sqrtf(nx*nx+ny*ny+nz*nz);
        float light = len>0.f ? (-.16f*nx - .46f*ny + .87f*nz)/len : .4f;
        points.push_back({x,-z,-y,light,u,v});
    }
    bool fit(const View& view) {
        float l=1000,r=-1000,t=1000,b=-1000;
        for (auto& p:points) {
            if (p.x<l) l=p.x;
            if (p.x>r) r=p.x;
            if (p.y<t) t=p.y;
            if (p.y>b) b=p.y;
        }
        if (r-l < .0001f) return false;
        const float scale=view.width/(r-l);
        for (auto& p:points) {
            p.x=((p.x-(l+r)*.5f)*scale+view.x)*samples;
            p.y=((p.y-(t+b)*.5f)*scale+view.y)*samples;
        }
        return true;
    }
    struct Texture { const unsigned char* pixels; int width,height,stride; };
    void triangle(int a,int b,int c,Texture tex) {
        const auto &p=points[a], &q=points[b], &r=points[c];
        const float area=(q.x-p.x)*(r.y-p.y)-(q.y-p.y)*(r.x-p.x);
        if (fabsf(area)<.001f) return;
        const int x0=int(fmaxf(0,fminf(p.x,fminf(q.x,r.x))));
        const int x1=int(fminf(side-1,fmaxf(p.x,fmaxf(q.x,r.x))));
        const int y0=int(fmaxf(0,fminf(p.y,fminf(q.y,r.y))));
        const int y1=int(fminf(side-1,fmaxf(p.y,fmaxf(q.y,r.y))));
        for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
            const float dx=x+.5f-p.x,dy=y+.5f-p.y;
            const float j=(dx*(r.y-p.y)-dy*(r.x-p.x))/area;
            const float k=(dy*(q.x-p.x)-dx*(q.y-p.y))/area;
            const float i=1.f-j-k;
            if (i<0 || j<0 || k<0) continue;
            const float depth=i*p.z+j*q.z+k*r.z;
            auto& out=surface[y*side+x];
            if (depth<=out.depth) continue;
            float lum=.55f;
            if (tex.pixels) {
                const float u=i*p.u+j*q.u+k*r.u,v=i*p.v+j*q.v+k*r.v;
                const int tx=int((u-floorf(u))*tex.width)%tex.width,ty=int((v-floorf(v))*tex.height)%tex.height;
                const auto* rgb=tex.pixels+ty*tex.stride+tx*4;
                lum=(rgb[0]+rgb[1]*2+rgb[2])/520.f;
            }
            const float light=i*p.light+j*q.light+k*r.light;
            out={depth,fminf(1.f,fmaxf(0.f,(light*.9f+.25f)*(.20f+lum)-.06f))};
        }
    }
    int value(int x,int y) const {
        float light=0;
        int n=0;
        for (int dy=0;dy<samples;++dy) for (int dx=0;dx<samples;++dx) {
            auto& a=surface[(y*samples+dy)*side+x*samples+dx];
            if (a.depth>-1000.f) ++n;
            light+=a.light;
        }
        return n ? int(248*fminf(1.f,fmaxf(0.f,3.7f*light/(samples*samples)-.42f))) : -1;
    }
    int ink(int x,int y) const {
        // A 1:5:1 filter removes subpixel highlights. Keep one black pixel
        // around the silhouette and use the original Beta gold ink levels.
        int sum=0;
        bool adjacent=false;
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
            const int v=value(x+i,y+j);
            if (v<0) continue;
            adjacent=true;
            sum+=v*(i ? 1 : 5)*(j ? 1 : 5);
        }
        if (value(x,y)<0) return adjacent ? 0 : -1;
        const int tone=sum/49;
        if (tone<42) return 0;
        if (tone<62) return 25;
        if (tone<90) return 61;
        if (tone<121) return 110;
        if (tone<151) return 160;
        return tone<180 ? 221 : 248;
    }
};

inline bool renderReward(RewardArt& art, int weapon) {
    // The Magnum can be a clump attachment or a separate atomic depending
    // on the selected rig. Both come from the same streamed model.
    const int id = CWeaponInfo::GetWeaponInfo(eWeaponType(weapon))->m_nModelId;
    if (id < 0 || id >= MODELINFOSIZE) return false;
    auto* model = CModelInfo::GetModelInfo(id);
    if (!model || !model->IsSimple()) return false;
    auto* atomic = (RpAtomic*)model->GetRwObject();
    auto* g = atomic ? RpAtomicGetGeometry(atomic) : nullptr;
    if (!g || !g->numMorphTargets || !g->triangles || g->numVertices <= 0 ||
        g->numVertices > 65535 || g->numTriangles <= 0 || g->numTriangles > 65535 ||
        !g->numTexCoordSets || !g->texCoords[0] || !g->morphTargets[0].vertices ||
        !g->morphTargets[0].normals || g->matList.numMaterials > 64) return false;

    // Frame the cylinder and trigger guard like the Beta pistol. The rotary
    // gun's joined mesh already tilts its barrel cluster up by half a radian.
    const auto view = weapon == WEAPONTYPE_MAGNUM
        ? RewardArt::View{0.f,.76f,.615f,-.04f,57.5f,31.f,24.f}
        : RewardArt::View{-.5f,.67f,.48f,.08f,61.f,28.5f,24.f};
    art.surface.resize(RewardArt::side * RewardArt::side);
    art.points.reserve(g->numVertices);
    for (int i=0; i<g->numVertices; ++i) {
        const auto& v = g->morphTargets[0].vertices[i];
        const auto& n = g->morphTargets[0].normals[i];
        const auto& uv = g->texCoords[0][i];
        if (!std::isfinite(v.x+v.y+v.z+n.x+n.y+n.z+uv.u+uv.v)) return false;
        art.add(v.x,v.y,v.z,n.x,n.y,n.z,uv.u,uv.v,view);
    }
    if (!art.fit(view)) return false;
    for (int index=0; index<g->matList.numMaterials; ++index) {
        auto* mat = g->matList.materials[index];
        auto* raster = mat && mat->texture ? mat->texture->raster : nullptr;
        auto* img = raster ? raster->toImage() : nullptr;
        RewardArt::Texture tex{};
        if (img) {
            img->convertTo32();
            if (img->depth == 32 && img->width > 0 && img->height > 0)
                tex = {img->pixels,img->width,img->height,img->stride};
        }
        for (int i=0; i<g->numTriangles; ++i) {
            const auto& tri = g->triangles[i];
            const auto* v = tri.v;
            if (tri.matId == index && v[0]<g->numVertices && v[1]<g->numVertices && v[2]<g->numVertices)
                art.triangle(v[0],v[1],v[2],tex);
        }
        if (img) RwImageDestroy(img);
    }
    return true;
}

inline void rewardPixel(unsigned char* pixel, const RewardArt& art, int x, int y, bool framed) {
    if (x<2 || x>=62 || y<4 || y>=45) {
        if (!framed) pixel[0]=pixel[1]=pixel[2]=pixel[3]=0;
        return;
    }
    const int tone = art.ink(x,y);
    const int light = tone < 0 ? 0 : tone;
    pixel[0] = light;
    pixel[1] = framed ? light*177/248 : light;
    pixel[2] = framed ? 0 : light;
    pixel[3] = tone < 0 ? 0 : 255;
}
}
