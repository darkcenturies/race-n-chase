#include <algorithm>
#include <array>
#include <set>

// Run on streamed models before paint substitution and environment maps.
namespace {
struct BetaFinish {
    bool tint, lighting, esperanto, body, matte;
    const char *windowMap;
    const char *modelName;
};

bool BetaLivery(const char *name)
{
    // Dedicated markings only. Some texture sheets also contain lamps, grilles
    // and body panels, so an alpha channel alone does not identify a decal.
    static const char *const decals[] = {
        "lcpd64", "lcpdbadge64", "lcpdhelv64", "rdtaxi21", "rdtaxi22", "e3taxi21",
        "ambudecals128", "hoodstagcolor64", "lcpd4bit64aback", "lcpdbadge4bit64",
        "mrwhoopdecals64", "mrwhoopdecals128", "mrwongsdecal4bit128", "poldecals128"
    };
    for (const char *decal : decals)
        if (!CGeneral::faststricmp(name, decal))
            return true;
    return false;
}

// Handle painted surfaces that have no primary/secondary paint marker.
// This runs before stock MatFX creation, including on previously matte meshes.
// Match both the model and its identifiable panel, never all unmarked materials.
bool BetaFixedPanel(const char *model, const char *map, const RwRGBA &color)
{
    if (color.alpha != 255)
        return false;
    auto is = [model](const char *id) { return !CGeneral::faststricmp(model, id); };
    auto uses = [map](const char *id) { return !CGeneral::faststricmp(map, id); };
    const unsigned rgb = (color.red << 16) | (color.green << 8) | color.blue;
    if (!map[0]) {
        if (is("blista")) return rgb == 0x2d1680;
        if (is("securica")) return rgb == 0x363c4e;
        if (is("rhino")) return rgb == 0x2f402e;
        if (is("barracks")) return rgb == 0x494e36;
        if (is("flatbed")) return rgb == 0x544f3f;
        if (is("trash")) return rgb == 0x354333;
        if (is("rcbandit")) return rgb == 0x584ac2 || rgb == 0xb34141 ||
                                  rgb == 0xdcd156 || rgb == 0xffffff;
        return false;
    }
    if (is("rcbandit"))
        return uses("rcbanditbody64") || uses("rcbanditbodyb64") ||
               uses("rcbanditbodyc64") || uses("rcbanditbodyd64");
    if (is("train"))
        return uses("subexteriora64") || uses("subexteriorb64") || uses("subextfront64") ||
               uses("subroof") || uses("subdoor");
    if (is("blista")) return uses("allcolor");
    if (is("diablos")) return uses("diablos4bit64");
    if (is("reefer")) return uses("reeferbodyc64");
    if (is("bus")) return uses("busbodyd64");
    if (is("hoods")) return uses("hoodsbodyc64") || uses("hoodsbodyd64");
    return false;
}

RpMaterial *BetaMaterial(RpMaterial *mat, void *data)
{
    const BetaFinish &finish = *static_cast<BetaFinish *>(data);
    const RwRGBA &color = *RpMaterialGetColor(mat);
    RwTexture *texture = RpMaterialGetTexture(mat);
    const char *name = texture ? RwTextureGetName(texture) : "";
    if (CollectionFeatures::BetaPackPaint()) {
        // A zero coefficient skips MatFX creation, even for shared window,
        // lettering and rotor textures and editable paint on the Escape.
        if (finish.matte)
            mat->surfaceProps.specular = 0.f;
        else if (BetaFixedPanel(finish.modelName, name, color))
            mat->surfaceProps.specular = 0.35f;
    }
    if (finish.lighting) {
        RwSurfaceProperties &surface = mat->surfaceProps;
        surface.ambient = texture && BetaLivery(name) ? 1.0f : 0.40f;
        surface.diffuse = 1.0f;
        // A zero coefficient opts out of RenderWare's environment map.
        if (surface.specular > 0.0f)
            surface.specular = 0.30f;
        // The native primary paint marker is still intact at this point.
        if (finish.esperanto && color.red == 60 && color.green == 255 && !color.blue && color.alpha == 255)
            surface.specular = 0.64f;
    }

    // Only the translucent uses are glass. The same maps also cover opaque trim.
    if (color.alpha > 0 && color.alpha <= 140) {
        const bool strip = finish.windowMap && !CGeneral::faststricmp(name, finish.windowMap);
        const bool glass = strip || (!texture && color.red == color.green && color.green == color.blue)
            || !CGeneral::faststricmp(name, "allcolor") || !CGeneral::faststricmp(name, "rdriviera00")
            || !CGeneral::faststricmp(name, "rdambulan00") || !CGeneral::faststricmp(name, "rdpickup00")
            || !CGeneral::faststricmp(name, "rdreliant00") || !CGeneral::faststricmp(name, "rdnova00");
        if (strip)
            RpMaterialSetTexture(mat, nil);
        if (glass && finish.tint && finish.esperanto) {
            const RwRGBA smoked = {8, 14, 20, 150};
            RpMaterialSetColor(mat, &smoked);
            mat->surfaceProps.specular = 0.10f;
        } else if (glass && (strip || finish.tint)) {
            const RwRGBA clear = {49, 49, 49, 64}, tinted = {18, 30, 40, 84};
            RpMaterialSetColor(mat, finish.tint ? &tinted : &clear);
        }
    }
    return mat;
}

// The PC renderer shows both sides. Several models also supply a second,
// reversed copy of each glass triangle. Compensate for that second blend.
bool BetaPairedGlass(const RpGeometry *geo, const rw::Mesh &mesh)
{
    if (!geo->morphTargets || !geo->morphTargets[0].vertices ||
        (geo->meshHeader->flags & rw::MeshHeader::TRISTRIP) || mesh.numIndices % 3)
        return false;
    const auto *vertices = geo->morphTargets[0].vertices;
    using Point = std::array<float, 3>;
    std::set<std::array<Point, 3>> faces;
    for (uint32 i = 0; i < mesh.numIndices; i += 3) {
        std::array<Point, 3> face;
        for (int j = 0; j < 3; ++j) {
            const uint16 index = mesh.indices[i + j];
            if (index >= geo->numVertices)
                return false;
            const auto &p = vertices[index];
            face[j] = {p.x, p.y, p.z};
        }
        std::sort(face.begin(), face.end());
        faces.insert(face);
    }
    return faces.size() * 6 <= mesh.numIndices && !faces.empty();
}

void BetaGlassLast(RpGeometry *geo, bool tint, bool esperanto)
{
    // Do this before D3D9 instancing. Each mesh must keep its own contiguous
    // slice of indices or librw will reject the layout and rebuild it.
    auto *header = geo->meshHeader;
    if (!header || geo->instData || (geo->flags & rw::Geometry::NATIVE) ||
        header->pad != sizeof(rw::MeshHeader) + sizeof(rw::Mesh) * header->numMeshes +
                       sizeof(uint16) * header->totalIndices)
        return;
    auto *meshes = header->getMeshes();
    auto *first = reinterpret_cast<uint16 *>(meshes + header->numMeshes);
    uint32 count = 0;
    for (int i = 0; i < header->numMeshes; ++i) {
        if (meshes[i].indices != first + count || meshes[i].numIndices > header->totalIndices - count)
            return;
        count += meshes[i].numIndices;
    }
    if (count != header->totalIndices)
        return;

    int end = header->numMeshes;
    for (int i = end - 1; i >= 0; --i) {
        auto &mesh = meshes[i];
        if (!mesh.material)
            continue;
        auto &color = mesh.material->color;
        const bool smoked = esperanto && tint && color.red == 8 && color.green == 14 &&
                             color.blue == 20 && color.alpha == 150;
        if (!smoked && !(tint ? color.red == 18 && color.green == 30 && color.blue == 40 && color.alpha == 84
                   : color.red == 49 && color.green == 49 && color.blue == 49 && color.alpha == 64))
            continue;
        if (BetaPairedGlass(geo, mesh))
            color.alpha = smoked ? 91 : (tint ? 46 : 34);
        if (--end == i)
            continue;
        auto *last = meshes[end].indices + meshes[end].numIndices;
        std::rotate(mesh.indices, mesh.indices + mesh.numIndices, last);
        std::rotate(meshes + i, meshes + i + 1, meshes + end + 1);
        meshes[0].indices = first;
        header->setupIndices();
    }
}

RpAtomic *BetaAtomic(RpAtomic *atomic, void *data)
{
    auto *geo = RpAtomicGetGeometry(atomic);
    RpGeometryForAllMaterials(geo, BetaMaterial, data);
    const BetaFinish &finish = *static_cast<BetaFinish *>(data);
    if (finish.body)
        WeightCarShell(atomic);
    if (finish.tint || finish.windowMap)
        BetaGlassLast(geo, finish.tint, finish.esperanto);
    return atomic;
}

void ApplyBetaFinish(CVehicleModelInfo *model)
{
    // The flyable Dodo uses the car class. Use handling so replacement
    // models inherit the same finish without depending on texture names.
    const bool aircraft = model->m_vehicleType == VEHICLE_TYPE_HELI ||
                          model->m_vehicleType == VEHICLE_TYPE_PLANE ||
                          (model->m_vehicleType == VEHICLE_TYPE_CAR && model->m_handlingId == HANDLING_DODO);
    BetaFinish finish = {CollectionFeatures::Component("beta-dark-glass", false),
                         CollectionFeatures::BetaVehicleLighting(),
                         !CGeneral::faststricmp(model->GetModelName(), "esperant"), false, aircraft, nil, model->GetModelName()};
    finish.body = finish.lighting && model->m_vehicleType == VEHICLE_TYPE_CAR &&
                  (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
                  CGeneral::faststricmp(model->GetModelName(), "dodo");
    if (!CollectionFeatures::IiiBeta() && !CollectionFeatures::BetaStory() && !finish.tint && !finish.lighting)
        return;
    const char *modelName = model->GetModelName();
    if (!CGeneral::faststricmp(modelName, "taxi"))
        finish.windowMap = "rdtaxi00";
    else if (!CGeneral::faststricmp(modelName, "police") || !CGeneral::faststricmp(modelName, "enforcer"))
        finish.windowMap = "allcolor";
    RpClumpForAllAtomics(model->m_clump, BetaAtomic, &finish);
    for (int i = 0; i < model->m_numComps; ++i)
        BetaAtomic(model->m_comps[i], &finish);
}
}
