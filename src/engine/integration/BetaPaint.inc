// Streamed body materials, after editable paint discovery and stock MatFX setup.
namespace {
RwTexture *reflectionTexture;

RwTexture *FinishReflection()
{
    if (reflectionTexture)
        return reflectionTexture;

    // Camera-space RGB lookup supplied by the active finish.
    std::vector<const std::string*> lines;
    for (const auto& r:ModData::Rows("vehicles"))
        if (r.size()==2 && r[0]=="rgb") lines.push_back(&r[1]);
    if (lines.empty() || lines.size()>1024) return nil;
    const int size=int(lines.size());
    for (const auto* line:lines)
        if (line->size()!=6*lines.size() || line->find_first_not_of("0123456789abcdef")!=std::string::npos) return nil;
    auto *img = RwImageCreate(size, size, 32);
    if (!img)
        return nil;
    auto *pixels = (RwUInt8*)RwMalloc(size * size * 4);
    if (!pixels) {
        RwImageDestroy(img);
        return nil;
    }
    auto digit=[](char c){ return c>='a' ? c-'a'+10 : c-'0'; };
    auto *dst=pixels;
    for (const auto* line:lines) {
        const auto* src=line->data();
        for (int i=0;i<size;++i) {
            for (int k=0;k<3;++k,src+=2) *dst++=uint8(16*digit(src[0])+digit(src[1]));
            *dst++=255;
        }
    }
    RwImageSetPixels(img, pixels);
    RwImageSetStride(img, size * 4);
    RwImageSetPalette(img, nil);
    RwInt32 width, height, depth, format;
    RwImageFindRasterFormat(img, rwRASTERTYPETEXTURE, &width, &height, &depth, &format);
    auto *raster = RwRasterCreate(width, height, depth, format);
    if (raster) {
        RwRasterSetFromImage(raster, img);
        reflectionTexture = RwTextureCreate(raster);
        if (reflectionTexture)
            RwTextureSetFilterMode(reflectionTexture, rwFILTERNEAREST);
        else
            RwRasterDestroy(raster);
    }
    RwImageDestroy(img);
    RwFree(pixels);
    return reflectionTexture;
}

bool EditablePaint(RpMaterial *const *list, RpMaterial *mat)
{
    for (; *list; ++list)
        if (*list == mat)
            return true;
    return false;
}

RpMaterial *ApplyPackMaterial(RpMaterial *mat, void *data)
{
    auto *car = static_cast<CVehicleModelInfo *>(data);
    const char *model = car->GetModelName();
    const auto& paint=VehicleRules::Paint();
    auto *texture=RpMaterialGetTexture(mat);
    const char *name=texture ? RwTextureGetName(texture) : "";
    const bool env=RpMatFXMaterialGetEffects(mat)==rpMATFXEFFECTENVMAP;
    float coefficient=paint.coefficient;
    bool panel=false;
    if (VehicleRules::Matches(model)) {
        for (const auto& r:ModData::Rows("vehicles")) {
            if (r.size()<3 || !VehicleRules::Same(model,r[1].c_str())) continue;
            float a,b;
            if (r[0]=="ambient" && r.size()==4 && ModData::Number(r[2],a) && ModData::Number(r[3],b) &&
                fabsf(mat->surfaceProps.ambient-a)<.001f) mat->surfaceProps.ambient=b;
            if (!env) continue;
            if (r[0]=="decal" && !r[2].empty()) {
                std::string lower(name);
                for (auto& c:lower) c=VehicleRules::Fold(c);
                if (r[2][0]=='=' ? !strcmp(name,r[2].c_str()+1) : lower.find(r[2])!=std::string::npos) {
                    RpMatFXMaterialSetEnvMapCoefficient(mat,0.f);
                    return mat;
                }
            }
            if (r[0]=="reflect" && r.size()==4 && r[2]==name && ModData::Number(r[3],a) &&
                RpMatFXMaterialGetEnvMapCoefficient(mat)>a) panel=true;
            if (r[0]=="coefficient" && ModData::Number(r[2],a) && a>=0) coefficient=a;
        }
    }
    if (!env) return mat;
    if (!panel && !EditablePaint(car->m_materials1, mat) && !EditablePaint(car->m_materials2, mat))
        return mat;

    if (VehicleRules::Reflection(model)) {
        if (auto *map = FinishReflection()) {
            RpMatFXMaterialSetupEnvMap(mat, map, nil, false, paint.strength);
            mat->surfaceProps.ambient = paint.materialAmbient;
            mat->surfaceProps.diffuse = paint.diffuse;
        }
    } else {
        RpMatFXMaterialSetEnvMapCoefficient(mat, coefficient);
    }
    return mat;
}

RpAtomic *ApplyPackAtomic(RpAtomic *atomic, void *data)
{
    RpGeometryForAllMaterials(RpAtomicGetGeometry(atomic), ApplyPackMaterial, data);
    return atomic;
}

void ApplyPackPaint(CVehicleModelInfo *model)
{
    if (!VehicleRules::PaintEnabled())
        return;
    if (VehicleRules::Reflection(model->GetModelName())) {
        // Set the spawn choice once. Explicit mission and garage colours still win.
        model->m_numColours = 1;
        model->m_colours1[0] = model->m_colours2[0] = VehicleRules::Paint().colour;
    }
    RpClumpForAllAtomics(model->m_clump, ApplyPackAtomic, model);
    for (int i = 0; i < model->m_numComps; ++i)
        ApplyPackAtomic(model->m_comps[i], model);
}
}
