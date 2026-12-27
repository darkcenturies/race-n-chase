#include <vector>
#include <rpmatfx.h>
namespace BetaStands {
#include "BetaWheel.inc"
static bool uses(RpMaterial *m, const char *name)
{
    return m && m->texture && !CGeneral::faststricmp(RwTextureGetName(m->texture), name);
}

// A flat cart reconstructed from the owner's plaza frame. The sign and the
// two red reflectors are separate regions of the surviving bagel texture.
struct Cart {
    struct Quad {
        RwV3d a, b, c, d;
        int material, light;
        float u0, v0, u1, v1;
    };
    std::vector<Quad> faces;
    bool broken;

    void ring(float x, float y, float lo, float hi, int material, int light,
              float u0, float v0, float u1, float v1)
    {
        const float xs[] = {-x,x,x,-x}, ys[] = {-y,-y,y,y};
        for (int i = 0; i < 4; ++i) {
            const int j = (i+1)%4;
            faces.push_back({{xs[i],ys[i],lo},{xs[j],ys[j],lo},
                             {xs[j],ys[j],hi},{xs[i],ys[i],hi},
                             material, i%2 ? light*4/5 : light, u0,v0,u1,v1});
        }
    }

    void cap(float x, float y, float z, int light)
    {
        faces.push_back({{-x,-y,z},{x,-y,z},{x,y,z},{-x,y,z},1,light,2,2,62,62});
    }

    // Same revolved profile as the E3 Fire Truck. Share ring vertices here
    // because this prop is prelit and has no per-face normals or tyre UVs.
    static constexpr int rings = sizeof(tyre)/sizeof(tyre[0]) - 2;
    static constexpr int wheelVertices = 2 + rings*steps;
    static constexpr int wheelTriangles = 2*rings*steps;

    void wheel(RpGeometry *g, int &vertex, int &index, float x, float y, float diameter)
    {
        const int base = vertex;
        for (auto &row : tyre) {
            const float radius = diameter*row[1];
            for (int i = 0; i < (radius ? steps : 1); ++i) {
                const float a = TWOPI*i/steps;
                g->morphTargets[0].vertices[vertex] = {
                    .48f+x+diameter*row[0], y-.22f+radius*cosf(a), -1.80f+diameter*.5f+radius*sinf(a)};
                g->texCoords[0][vertex] = {0,0};
                g->colors[vertex++] = {rubber[0],rubber[1],rubber[2],255};
            }
        }
        auto at = [&](int row, int i) -> uint16 {
            if (!row) return base;
            if (row > rings) return vertex-1;
            return base+1+(row-1)*steps+i%steps;
        };
        for (int row = 0; row <= rings; ++row) for (int i = 0; i < steps; ++i) {
            const auto a = at(row,i), b = at(row,i+1), c = at(row+1,i+1), d = at(row+1,i);
            if (a != b) g->triangles[index++] = {{a,b,c},3};
            if (c != d) g->triangles[index++] = {{a,c,d},3};
        }
    }

    void build(RpAtomic *atomic, RpMaterial **m)
    {
        ring(.91f,1.39f,-1.37f,-.39f,0,248,1,32,63,61);
        ring(.90f,1.38f,-1.48f,-1.37f,1,56,1,6,63,20);
        ring(.97f,1.44f,-.40f,-.32f,1,158,1,8,63,18);
        cap(.97f,1.44f,-.32f,205);
        // Recess the service cabinet, leaving a narrow ledge and corner posts.
        ring(.77f,1.20f,-.32f,1.18f,2,192,1,1,63,62);
        for (float x : {-.87f,.87f}) for (float y : {-1.34f,1.34f}) {
            const auto first = faces.size();
            ring(.045f,.045f,-.32f,1.18f,1,62,12,2,16,62);
            for (auto k = first; k < faces.size(); ++k)
                for (auto p : {&faces[k].a,&faces[k].b,&faces[k].c,&faces[k].d}) {
                    p->x += x; p->y += y;
                }
        }
        ring(.79f,1.22f,.13f,.19f,1,135,2,7,62,14);
        ring(.79f,1.22f,.72f,.77f,1,130,2,7,62,14);
        ring(.96f,1.43f,1.12f,1.19f,1,92,3,7,60,14);
        ring(.98f,1.45f,1.19f,1.62f,0,255,1,3,63,19);
        ring(.99f,1.46f,1.62f,1.69f,1,170,1,6,62,19);
        cap(.99f,1.46f,1.69f,213);

        auto *g = RpGeometryCreate(int(faces.size()*4)+4*wheelVertices,
            int(faces.size()*2)+4*wheelTriangles,
            rpGEOMETRYPOSITIONS | rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT | rpGEOMETRYMODULATEMATERIALCOLOR);
        if (!g) return;
        for (int i : {1,2,4})
            if (g->matList.appendMaterial(m[i]) < 0) { g->destroy(); return; }
        auto *plain = rw::Material::create();
        if (!plain) { g->destroy(); return; }
        const int slot = g->matList.appendMaterial(plain);
        plain->destroy();
        if (slot != 3) { g->destroy(); return; }
        int vertex = 0, index = 0;
        for (auto &q : faces) {
            auto point = [&](RwV3d p, float u, float v) {
                if (broken && p.z > -.32f) {
                    const float t = (p.z+.32f)/2.01f;
                    p.z -= t*(.61f+.26f*p.x+.13f*p.y);
                    p.x += .34f*t;
                    p.y -= .18f*t;
                }
                p.x += .48f; p.y -= .22f;
                g->morphTargets[0].vertices[vertex] = p;
                g->texCoords[0][vertex] = {u/64,v/64};
                const auto l = (uint8)q.light;
                g->colors[vertex++] = {l,l,l,255};
            };
            const uint16 a = vertex, b = vertex+1, c = vertex+2, d = vertex+3;
            point(q.a,q.u0,q.v1); point(q.b,q.u1,q.v1);
            point(q.c,q.u1,q.v0); point(q.d,q.u0,q.v0);
            g->triangles[index++] = {{a,b,c}, (uint16)q.material};
            g->triangles[index++] = {{a,c,d}, (uint16)q.material};
        }
        for (float x : {-.91f,.91f}) {
            wheel(g,vertex,index,x,1.05f,.46f);
            wheel(g,vertex,index,x,-.98f,.76f);
        }
        g->calculateBoundingSphere();
        g->unlock();
        RpAtomicSetGeometry(atomic, g, 0);
        g->destroy();
    }
};

static void apply(const char *name, RpAtomic *atomic, int n)
{
    auto *g = RpAtomicGetGeometry(atomic);
    if (!g || g->instData || (g->flags & rw::Geometry::NATIVE)) return;
    if (g->numVertices == 312 && g->numTriangles == 264 && g->matList.numMaterials == 1 &&
        !CGeneral::faststricmp(name, "bullion") && BetaPress::Enabled("beta-gold-bullion")) {
        auto *bar = g->matList.materials[0];
        if (!uses(bar, "yellow64") || !g->colors) return;
        // The unwrapped model relies on vertex shading. Keep its relief and a
        // small amount of the original streak reflection on top of the gold.
        for (int i = 0; i < g->numVertices; ++i) {
            auto &c = g->colors[i];
            c.green = c.green * 77 / 100;
            c.blue = c.blue * 21 / 100;
        }
        if (RpMatFXMaterialGetEffects(bar) == rpMATFXEFFECTENVMAP)
            RpMatFXMaterialSetEnvMapCoefficient(bar, .28f);
    }
    if (g->numVertices != 227 || g->numTriangles != 100 || g->matList.numMaterials != 6 ||
        !g->numTexCoordSets || !g->texCoords[0] || !g->triangles ||
        CGeneral::faststricmp(name, "coffee") || !BetaPress::Enabled("beta-bagels")) return;
    auto **m = g->matList.materials;
    if (!uses(m[1], "bagelstand02_64") || !uses(m[2], "bagelstand04_64") ||
        !uses(m[3], "espresso_128") || !uses(m[4], "junk_cook1") || !uses(m[5], "espresso_64")) return;
    Cart cart;
    cart.broken = n != 0;
    cart.build(atomic, m);
}
}
