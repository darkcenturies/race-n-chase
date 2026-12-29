#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "SceneryRoof.h"
#include "ModelServices.h"
#include <string>
#include <cctype>

using namespace Scenery;

RNC_EXPORT bool Setting(const char* ini,int write) {
    char profile[128];
    auto length=GetEnvironmentVariableA("RNC_MOD_PROFILE",profile,sizeof profile);
    if(!length || length>=sizeof profile)return false;
    if(write>=0)WritePrivateProfileStringA("SceneryLODs",profile,write?"1":"0",ini);
    return GetPrivateProfileIntA("SceneryLODs",profile,std::strcmp(profile,"Clean re3")!=0,ini)!=0;
}

// The player owns geometry and materials. The module retains no game assets.
RNC_EXPORT float Range(const char* name, float nativeRange, float radius) {
    std::string s(name);
    for(char& c:s) c=char(std::tolower((unsigned char)c));
    if(s.size()<3 || s.compare(0,3,"lod")==0 || nativeRange<65 || nativeRange>300) return 0;
    for(const char* token:{"shad","shadow","light","lamp","glass","neon","wire","under","subway",
            "tunnel","poster","graff","billb","spotbeam","decal","interior","window","sign","gate",
            "barrier","crane","rubbish","fence","track","garage_d","door","banner","islandlod",
            "dirt","bridge_lift","basement","bsemnt","_ug","smoke","steam"})
        if(s.find(token)!=std::string::npos) return 0;
    if(s.find("bush")!=std::string::npos) return 390;
    if(s.find("tree")!=std::string::npos || s.find("vegp")!=std::string::npos)
        return nativeRange>=180 ? 1250 : 680;
    if(radius<6 || !std::isfinite(radius)) return 0;
    return std::clamp(std::max(nativeRange*2.5f,radius*22),360.f,3000.f);
}

// These matched blocks lack a roof or, at the office, the street-facing
// platform in their distant shell. Prefer the reduced mate while resident.
RNC_EXPORT bool UseMate(const char* name) {
    return !_stricmp(name,"LODnhallbig") || !_stricmp(name,"LODpe_build_kb") || !_stricmp(name,"LODswcentralbld1") ||
           !_stricmp(name,"LODswcentralbld4") || !_stricmp(name,"LODs_bildkb_4");
}

// Only reviewed shell families. Never infer a roof from the bounding box
// of tracks, ruined houses, tunnels, a canopy or the opening of a bridge.
RNC_EXPORT int Roof(const char* name) {
    for(const char* n:{"LODel4","LODel5","Hotel4","Hotel5","comswcentralbld5","LODswcentralbld5"})
        if(!_stricmp(n,name))return 2;
    for(const char* n:{"LODhibuild2","LODnabuilds07","LODnabuilds08","LODscrap_5","LODaperkb3_nit",
        "LODgstarbuild","LODoudet","LODy_skyscrp26b","tcsky_skyscrp6","LODck3_scraper3",
        "LODswcentralbld7","LODswcentralbld6","LODswcentralbld4",
        "LODswcentralbld3","LODswcentralbld2","LODswcentralbld1","col_comp3","newuni_gz","LODel2",
        "block4_ten2","townhallbig","LODtiron1b","kmricndo02","kmricndo01","block4_ten1","Hotel",
        "LODel","newblokb","block4_ten3","LODblokb","newdockbuilding2","LODtiron1","LODtiron1c",
        "LODtower2","LODtower1","LODpe_build_kb","building5"})
        if(!_stricmp(n,name))return true;
    return false;
}

RNC_EXPORT RpGeometry* Generate(const ModelServices& host,RpGeometry* g,bool distant,int roof,int* added) {
    if(!g || g->numMorphTargets!=1 || !g->morphTargets || !g->morphTargets[0].vertices ||
        !g->triangles || g->numVertices<3 || g->numVertices>65535 || g->numTriangles<1 ||
        g->numTriangles>30000 || g->numTexCoordSets>2 || (g->flags & 0x3000000))return nullptr;
    auto& morph=g->morphTargets[0];
    std::vector<Point> p;
    std::vector<Face> faces;
    for(int i=0;i<g->numVertices;i++) {
        const auto v=morph.vertices[i];
        if(!(std::abs(v.x)<10000 && std::abs(v.y)<10000 && std::abs(v.z)<10000))return nullptr;
        p.push_back({v.x,v.y,v.z});
    }
    for(int i=0;i<g->numTriangles;i++) {
        auto t=g->triangles[i];
        if(t.matId>=g->matList.numMaterials || std::max({t.v[0],t.v[1],t.v[2]})>=g->numVertices)return nullptr;
        faces.push_back({t.v[0],t.v[1],t.v[2]});
    }
    auto fill=roof==2?slab(p,faces):roof?caps(p,faces):std::vector<Face>{};
    if(fill.empty() && !distant)return nullptr;
    // Cluster positions, retaining material seams and UVs. Keep cap rims
    // fixed so the near and far versions meet at the same silhouette.
    std::vector<int> rep(p.size(),-1);
    for(auto f:fill)for(int i:f)rep[i]=i;
    std::map<std::array<int,3>,int> cells;
    float cell=std::clamp(morph.boundingSphere.radius*.052f,.32f,2.4f);
    for(int i=0;i<g->numVertices;i++){
        auto v=p[i];
        if(!distant || rep[i]!=-1){rep[i]=i;continue;}
        rep[i]=cells.emplace(std::array<int,3>{int(std::round(v.x/cell)),int(std::round(v.y/cell)),
                                              int(std::round(v.z/cell))},i).first->second;
    }
    std::vector<rw::Triangle> tris;
    for(int i=0;i<g->numTriangles;i++){
        auto t=g->triangles[i];
        int a=rep[t.v[0]],b=rep[t.v[1]],c=rep[t.v[2]];
        if(a!=b && a!=c && b!=c)tris.push_back(t);
    }
    if(tris.size()*3<faces.size())return nullptr;
    if(tris.size()==faces.size() && fill.empty())return nullptr;
    if(g->numVertices+fill.size()*3>65535)return nullptr;
    auto out=host.createGeometry(g->numVertices+int(fill.size())*3,int(tris.size()+fill.size()),
                                 (g->flags&~1u)|(g->numTexCoordSets<<16));
    if(!out)return nullptr;
    for(int i=0;i<g->matList.numMaterials;i++)
        if(host.append(out,g->matList.materials[i])!=i){host.dropGeometry(out);return nullptr;}
    auto& dst=out->morphTargets[0];
    for(int i=0;i<g->numVertices;i++){
        dst.vertices[i]=morph.vertices[rep[i]];
        if(dst.normals)dst.normals[i]=morph.normals[i];
        if(out->colors)out->colors[i]=g->colors[i];
        for(int j=0;j<g->numTexCoordSets;j++)out->texCoords[j][i]=g->texCoords[j][i];
    }
    std::copy(tris.begin(),tris.end(),out->triangles);
    if(!fill.empty()){
        auto m=host.createMaterial();
        if(!m){host.dropGeometry(out);return nullptr;}
        // A neutral tiled surface stays legible from above even when the
        // original shell ignores material colour. No external roof assets.
        if(out->numTexCoordSets){
            auto* image=host.createImage(64,64,32);
            if(image && image->pixels){
                for(int y=0;y<64;y++)for(int x=0;x<64;x++){
                    auto* pixel=image->pixels+y*image->stride+x*4;
                    int shade=121+(x*17+y*41+x*y*3)%11-((!x || !y)?17:0);
                    pixel[0]=shade;pixel[1]=shade;pixel[2]=shade+3;pixel[3]=255;
                }
                if(auto* raster=host.createRaster(image))host.setImage(m,raster,"SceneryRoof");
            }
            if(image)host.dropImage(image);
        }
        if(!m->texture)m->color={107,105,101,255};
        int slot=host.append(out,m);
        host.dropMaterial(m);
        if(slot<0){host.dropGeometry(out);return nullptr;}
        int n=g->numVertices,k=int(tris.size());
        for(auto f:fill){
            out->triangles[k++]={{uint16(n),uint16(n+1),uint16(n+2)},uint16(slot)};
            for(int i:f){
                dst.vertices[n]=morph.vertices[i];
                if(dst.normals)dst.normals[n]={0,0,1};
                if(out->colors)out->colors[n]={172,172,171,255};
                for(int j=0;j<g->numTexCoordSets;j++)out->texCoords[j][n]={p[i].x/9.f,p[i].y/9.f};
                ++n;
            }
        }
        *added=int(fill.size());
    }
    host.bounds(out);
    host.unlock(out);
    return out;
}
