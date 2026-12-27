// Streamed body materials, after editable paint discovery and stock MatFX setup.
namespace {
RwTexture *stretchBands;

RwTexture *StretchReflection()
{
    if (stretchBands)
        return stretchBands;

    // Camera-space lookup. The dark middle shades a panel facing the viewer.
    // Nearest filtering keeps the diagonal blue steps distinct in motion.
    constexpr int size = 128;
    static const int blues[][3] = {
        {25,45,106}, {48,68,139}, {49,87,143}, {67,105,143},
        {49,57,112}, {47,68,138}, {25,47,105}, {46,67,135}
    };
    static const int roof[][3] = {
        {12,5,3}, {20,8,4}, {28,12,8}, {41,24,18}, {31,28,40}, {45,50,73}, {68,74,97}
    };
    auto *img = RwImageCreate(size, size, 32);
    if (!img)
        return nil;
    auto *pixels = (RwUInt8*)RwMalloc(size * size * 4);
    if (!pixels) {
        RwImageDestroy(img);
        return nil;
    }
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            float x = fabsf((i + .5f) * 2 / size - 1.f);
            float y = 1.f - (j + .5f) * 2 / size;
            int stripe = int(floorf((y + .28f) * 22.f + x * 2.7f + 16.3f));
            stripe = (stripe % 8 + 8) % 8;
            float mix = Clamp((x - .30f) / .25f, 0.f, 1.f) *
                        Clamp((.34f - y) * 4.7f, 0.f, 1.f) * Clamp((y + .68f) * 4.5f, 0.f, 1.f);
            const int dark[] = {12, 6, 3};
            const int *base = dark;
            if (y > .35f) {
                int col = (i + 2 * j) / 3;
                int r = (i / 3 + j / 2) % 3;
                if (j <= 10 && (i < 65 || i > 74)) r = (i / 3 + j * 3) % 4;
                if (i < 65 && j < 10 && i > 47) r = (i / 3 + j / 2) % 3 + 3;
                if (i < 63 && i > 50 && j < 7) r = (i / 4 + j / 2) % 3 + 4;
                if ((col * 13 + 3 * col * col) % 11 % 3 == 0 && r > 2) r -= 2;
                if (j >= 12) r %= 2;
                base = roof[r];
            }
            auto *p = pixels + 4 * (i + size * j);
            for (int k = 0; k < 3; ++k)
                p[k] = uint8((base[k] + mix * (blues[stripe][k] - base[k])) * 1.6f);
            p[3] = 255;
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
        stretchBands = RwTextureCreate(raster);
        if (stretchBands)
            RwTextureSetFilterMode(stretchBands, rwFILTERNEAREST);
        else
            RwRasterDestroy(raster);
    }
    RwImageDestroy(img);
    RwFree(pixels);
    return stretchBands;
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
    const bool taxi = !CGeneral::faststricmp(model, "taxi");
    // The alpha taxi has its own baked ambient reduction. Avoid applying it twice.
    if (taxi && fabsf(mat->surfaceProps.ambient - .34f) < .001f)
        mat->surfaceProps.ambient = 1.f;
    if (RpMatFXMaterialGetEffects(mat) != rpMATFXEFFECTENVMAP)
        return mat;

    auto *texture = RpMaterialGetTexture(mat);
    const char *name = texture ? RwTextureGetName(texture) : "";
    const bool police = !CGeneral::faststricmp(model, "police");
    const bool enforcer = !CGeneral::faststricmp(model, "enforcer");
    const bool decal =
        (taxi && (strstr(name, "rdtaxi") || strstr(name, "e3taxi"))) ||
        ((police || enforcer) && (strstr(name, "Lcpd") || strstr(name, "LCPD") ||
                                  strstr(name, "lcpd") || strstr(name, "badge"))) ||
        (!CGeneral::faststricmp(model, "coach") && !strcmp(name, "coach128")) ||
        (!CGeneral::faststricmp(model, "cabbie") && strstr(name, "rdcabbie"));
    if (decal) {
        RpMatFXMaterialSetEnvMapCoefficient(mat, 0.f);
        return mat;
    }
    const bool panel = (police || enforcer) && RpMatFXMaterialGetEnvMapCoefficient(mat) > .99f &&
        (!strcmp(name, "@hite") || !strcmp(name, "allcolor") ||
         (police && (!strcmp(name, "boot64") || !strcmp(name, "boota64") ||
                     !strcmp(name, "doorfront64") || !strcmp(name, "testroof64"))));
    if (!panel && !EditablePaint(car->m_materials1, mat) && !EditablePaint(car->m_materials2, mat))
        return mat;

    if (!CGeneral::faststricmp(model, "stretch")) {
        if (auto *map = StretchReflection()) {
            RpMatFXMaterialSetupEnvMap(mat, map, nil, false, 1.f);
            mat->surfaceProps.ambient = .10f / .65f;
            mat->surfaceProps.diffuse = .135f;
        }
    } else {
        RpMatFXMaterialSetEnvMapCoefficient(mat, !CGeneral::faststricmp(model, "esperant") ? .70f : .35f);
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
    if (!CollectionFeatures::BetaPackPaint())
        return;
    if (!CGeneral::faststricmp(model->GetModelName(), "stretch")) {
        // Set the spawn choice once. Explicit mission and garage colours still win.
        model->m_numColours = 1;
        model->m_colours1[0] = model->m_colours2[0] = 50;
    }
    RpClumpForAllAtomics(model->m_clump, ApplyPackAtomic, model);
    for (int i = 0; i < model->m_numComps; ++i)
        ApplyPackAtomic(model->m_comps[i], model);
}
}
