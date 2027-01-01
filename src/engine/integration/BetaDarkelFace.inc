// Included inside the collection host's anonymous namespace.
// The PC contact has a single rigid, bearded head. X is vertical, Y is forward.
// Extract articulation from the dialogue buffer only, never the cane source.
struct DarkelPerformance {
    struct Rig {
        int rate, seconds, block, vertices, anchor, upper, lower, left, right, rgb[6];
        float anchorX, upperY, lowerX, tolerance, x, y, width, floor, height, angle;
        float noise, gain, attack, release, start, duration, pitch, tilt, bias, amplitude, frequency, pose;
        float span, expand, arch, bend, bottom, top, lo, hi, depth, threshold;
    };
    static const Rig& rig()
    {
        static const auto parsed=[]() -> Rig {
            Rig d{};
            bool mesh=false, bind=false, motion=false, mouth=false;
            for (const auto& row:ModData::Rows("missions")) {
                if (row.empty()) continue;
                size_t i=1;
                if (row[0]=="face-rig") {
                    if (mesh || row.size()!=10) return {};
                    for (auto v:{&d.rate,&d.seconds,&d.block,&d.vertices,&d.anchor,&d.upper,&d.lower,&d.left,&d.right})
                        if (!ModData::Integer(row[i++],*v) || *v<0 || *v>65535) return {};
                    if (d.rate<8000 || d.rate>48000 || !d.seconds || d.seconds>60 || d.block<16 ||
                        d.rate%d.block || d.anchor>=d.vertices || d.upper>=d.vertices ||
                        d.lower>=d.vertices || d.left>=d.vertices || d.right>=d.vertices) return {};
                    mesh=true;
                } else if (row[0]=="face-bind") {
                    if (bind || row.size()!=11) return {};
                    for (auto v:{&d.anchorX,&d.upperY,&d.lowerX,&d.tolerance,&d.x,&d.y,&d.width,&d.floor,&d.height,&d.angle})
                        if (!ModData::Number(row[i++],*v) || std::abs(*v)>1) return {};
                    if (d.tolerance<=0 || d.width<=0 || d.height<=0) return {};
                    bind=true;
                } else if (row[0]=="face-motion") {
                    if (motion || row.size()!=13) return {};
                    for (auto v:{&d.noise,&d.gain,&d.attack,&d.release,&d.start,&d.duration,&d.pitch,&d.tilt,
                                 &d.bias,&d.amplitude,&d.frequency,&d.pose})
                        if (!ModData::Number(row[i++],*v) || std::abs(*v)>60000) return {};
                    if (d.duration<=0 || d.attack<0 || d.attack>1 || d.release<0 || d.release>1) return {};
                    motion=true;
                } else if (row[0]=="face-mouth") {
                    if (mouth || row.size()!=17) return {};
                    for (auto v:{&d.span,&d.expand,&d.arch,&d.bend,&d.bottom,&d.top,&d.lo,&d.hi,&d.depth,&d.threshold})
                        if (!ModData::Number(row[i++],*v) || std::abs(*v)>1) return {};
                    for (auto& v:d.rgb) if (!ModData::Integer(row[i++],v) || v<0 || v>255) return {};
                    if (d.span<0 || d.expand<0 || d.span+d.expand>=1 || d.lo>=d.hi) return {};
                    mouth=true;
                }
            }
            return mesh && bind && motion && mouth ? d : Rig{};
        }();
        return parsed;
    }
    std::vector<float> level;
    std::vector<RwV3d> rest;
    RpGeometry *posed = nullptr;
    RwMatrix world{};
    float amount = 0;

    void analyse(const int16_t *pcm, uint32_t count, uint32_t rate)
    {
        const auto& d=rig();
        if (!d.rate || !CollectionFeatures::SessionPolicy("ContactScene") ||
            rate!=unsigned(d.rate) || count!=d.seconds*rate) return;
        level.assign(count/d.block+1,0.f);
        rest.resize(d.vertices);
        float last = 0;
        for (size_t i = 0; i < level.size() - 1; ++i) {
            double sum = 0;
            for (size_t j = 0; j < size_t(d.block); ++j) {
                const double x = pcm[d.block * i + j] / 32768.;
                sum += x * x;
            }
            const float rms = float(std::sqrt(sum / d.block));
            const float target = std::clamp((rms - d.noise) * d.gain, 0.f, 1.f);
            last += (target - last) * (target > last ? d.attack : d.release);
            level[i] = last;
        }
    }

    static RpAtomic *pose(RpAtomic *atomic, void *frame)
    {
        if (RpAtomicGetFrame(atomic) != frame) return atomic;
        auto *g = RpAtomicGetGeometry(atomic);
        const auto& d=rig();
        if (!g || RpGeometryGetNumVertices(g) != d.vertices) return atomic;
        auto *v = RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g, 0));
        if (!v || std::abs(v[d.anchor].x - d.anchorX) > d.tolerance ||
            std::abs(v[d.upper].y - d.upperY) > d.tolerance || std::abs(v[d.lower].x - d.lowerX) > d.tolerance)
            return atomic;
        auto &face = current();
        face.posed = g;
        RpGeometryLock(g, rpGEOMETRYLOCKVERTICES);
        std::copy_n(v, face.rest.size(), face.rest.begin());
        for (size_t i = 0; i < face.rest.size(); ++i) {
            // Hinge the whole beard including the duplicated seam vertices.
            const float weight = std::clamp((d.x - v[i].x) / d.width, 0.f, 1.f)
                               * std::clamp((v[i].y - d.floor) / d.height, 0.f, 1.f);
            const float angle = weight * face.amount * d.angle;
            const float x = v[i].x - d.x, y = v[i].y - d.y;
            v[i].x += x * (std::cos(angle) - 1) - y * std::sin(angle);
            v[i].y += x * std::sin(angle) + y * (std::cos(angle) - 1);
        }
        RpGeometryUnlock(g);
        return nullptr;
    }

    void begin(RpClump *clump, RwFrame *frame, RwMatrix &transform, uint32_t ms)
    {
        const auto& d=rig();
        if (!frame || level.empty() || !CollectionFeatures::SessionPolicy("ContactScene") ||
            ms>=unsigned(d.seconds*1000)) return;
        const float sample=ms*(d.rate/d.block*.001f);
        const size_t i = size_t(sample);
        if (i+1>=level.size()) return;
        amount = level[i] + (sample - i) * (level[i+1] - level[i]);
        const float laugh = std::clamp((ms - d.start) / d.duration, 0.f, 1.f);
        const float pitch = amount * (d.pitch + d.tilt * laugh)
                          + laugh * (d.bias + d.amplitude * std::sin(ms * d.frequency));
        const CVector up(transform.right), forward(transform.up);
        transform.up = forward * std::cos(pitch) + up * std::sin(pitch);
        transform.right = up * std::cos(pitch) - forward * std::sin(pitch);
        RwMatrixUpdate(&transform);
        world = transform;
        if (amount > d.pose) RpClumpForAllAtomics(clump, pose, frame);
    }

    void mouth(const RwV3d *v)
    {
        // Both halves lie on the two deformed triangles between beard and moustache.
        const auto& d=rig();
        const float span=v[d.upper].x-v[d.lower].x;
        if (std::abs(span)<1.e-6f) return;
        RwIm3DVertex strip[14]{};
        for (int j = -3; j <= 3; ++j) {
            const float side = std::abs(j) / 3.f;
            const float f = side * (d.span + amount * d.expand);
            const int corner = j < 0 ? d.left : d.right;
            for (int row = 0; row < 2; ++row) {
                const float arch = d.arch + d.bend * side * side;
                const float opening = (row ? d.bottom : d.top) * amount * std::sqrt(1 - side * side);
                const float along = std::clamp(((arch + opening) * span - f * (v[d.upper].x - v[corner].x))
                                              / ((1 - f) * span), d.lo, d.hi);
                CVector p = (CVector(v[d.upper]) * (1 - along) + CVector(v[d.lower]) * along) * (1 - f)
                          + CVector(v[corner]) * f;
                auto *vert = &strip[2 * (j + 3) + row];
                RwIm3DVertexSetPos(vert, p.x, p.y + d.depth, p.z);
                RwIm3DVertexSetRGBA(vert, d.rgb[row*3], d.rgb[row*3+1], d.rgb[row*3+2], 255);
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
        if (draw && amount > rig().threshold) mouth(v);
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
