// Included inside the collection host's anonymous namespace.
// The PC contact has a single rigid, bearded head. X is vertical, Y is forward.
// Extract articulation from the dialogue buffer only, never the cane source.
struct DarkelPerformance {
    std::array<float, 931> level{};
    std::array<RwV3d, 162> rest{};
    RpGeometry *posed = nullptr;
    RwMatrix world{};
    float amount = 0;

    void analyse(const int16_t *pcm, uint32_t count, uint32_t rate)
    {
        if (!CollectionFeatures::BetaStory() || rate != 24000 || count != 31 * rate)
            return;
        float last = 0;
        for (size_t i = 0; i < level.size() - 1; ++i) {
            double sum = 0;
            for (size_t j = 0; j < 800; ++j) {
                const double x = pcm[800 * i + j] / 32768.;
                sum += x * x;
            }
            const float rms = float(std::sqrt(sum / 800));
            const float target = std::clamp((rms - .021f) * 6.7f, 0.f, 1.f);
            last += (target - last) * (target > last ? .77f : .52f);
            level[i] = last;
        }
    }

    static RpAtomic *pose(RpAtomic *atomic, void *frame)
    {
        if (RpAtomicGetFrame(atomic) != frame) return atomic;
        auto *g = RpAtomicGetGeometry(atomic);
        if (!g || RpGeometryGetNumVertices(g) != 162) return atomic;
        auto *v = RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g, 0));
        if (!v || std::abs(v[42].x + .046f) > .002f ||
            std::abs(v[14].y - .114f) > .002f || std::abs(v[38].x - .012f) > .002f)
            return atomic;
        auto &face = current();
        face.posed = g;
        RpGeometryLock(g, rpGEOMETRYLOCKVERTICES);
        std::copy_n(v, face.rest.size(), face.rest.begin());
        for (size_t i = 0; i < face.rest.size(); ++i) {
            // Hinge the whole beard including the duplicated seam vertices.
            const float weight = std::clamp((.026f - v[i].x) / .018f, 0.f, 1.f)
                               * std::clamp((v[i].y - .037f) / .069f, 0.f, 1.f);
            const float angle = weight * face.amount * .247f;
            const float x = v[i].x - .026f, y = v[i].y - .025f;
            v[i].x += x * (std::cos(angle) - 1) - y * std::sin(angle);
            v[i].y += x * std::sin(angle) + y * (std::cos(angle) - 1);
        }
        RpGeometryUnlock(g);
        return nullptr;
    }

    void begin(RpClump *clump, RwFrame *frame, RwMatrix &transform, uint32_t ms)
    {
        if (!frame || !CollectionFeatures::BetaStory() || ms >= 31000) return;
        const float sample = ms * .03f;
        const size_t i = size_t(sample);
        amount = level[i] + (sample - i) * (level[i+1] - level[i]);
        const float laugh = std::clamp((ms - 21400.f) / 1350.f, 0.f, 1.f);
        const float pitch = amount * (.026f + .092f * laugh)
                          + laugh * (.052f + .041f * std::sin(ms * .009f));
        const CVector up(transform.right), forward(transform.up);
        transform.up = forward * std::cos(pitch) + up * std::sin(pitch);
        transform.right = up * std::cos(pitch) - forward * std::sin(pitch);
        RwMatrixUpdate(&transform);
        world = transform;
        if (amount > .026f) RpClumpForAllAtomics(clump, pose, frame);
    }

    void mouth(const RwV3d *v)
    {
        // Both halves lie on the two deformed triangles between beard and moustache.
        RwIm3DVertex strip[14]{};
        for (int j = -3; j <= 3; ++j) {
            const float side = std::abs(j) / 3.f;
            const float f = side * (.39f + amount * .085f);
            const int corner = j < 0 ? 53 : 15;
            for (int row = 0; row < 2; ++row) {
                const float span = v[14].x - v[38].x;
                const float arch = .48f + .20f * side * side;
                const float opening = (row ? .43f : -.32f) * amount * std::sqrt(1 - side * side);
                const float along = std::clamp(((arch + opening) * span - f * (v[14].x - v[corner].x))
                                              / ((1 - f) * span), .015f, .99f);
                CVector p = (CVector(v[14]) * (1 - along) + CVector(v[38]) * along) * (1 - f)
                          + CVector(v[corner]) * f;
                auto *vert = &strip[2 * (j + 3) + row];
                RwIm3DVertexSetPos(vert, p.x, p.y + .0013f, p.z);
                RwIm3DVertexSetRGBA(vert, row ? 43 : 14, row ? 22 : 10, row ? 23 : 12, 255);
            }
        }
        void *raster = nullptr, *cull = nullptr;
        RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &raster);
        RwRenderStateGet(rwRENDERSTATECULLMODE, &cull);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
        RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);
        if (RwIm3DTransform(strip, 14, &world, 0)) {
            RwImVertexIndex indices[] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13};
            RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRISTRIP, indices, 14);
            RwIm3DEnd();
        }
        RwRenderStateSet(rwRENDERSTATECULLMODE, cull);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, raster);
    }

    void restore(bool draw)
    {
        if (!posed) return;
        auto *v = RpMorphTargetGetVertices(RpGeometryGetMorphTarget(posed, 0));
        if (draw && amount > .08f) mouth(v);
        RpGeometryLock(posed, rpGEOMETRYLOCKVERTICES);
        std::copy(rest.begin(), rest.end(), v);
        RpGeometryUnlock(posed);
        posed = nullptr;
    }

    static DarkelPerformance &current()
    {
        static DarkelPerformance instance;
        return instance;
    }
};
