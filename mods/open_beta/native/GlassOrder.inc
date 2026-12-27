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

void BetaGlassLast(RpGeometry *geo, bool tint, bool esperanto, void (*setup)(rw::MeshHeader*))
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
        setup(header);
    }
}
