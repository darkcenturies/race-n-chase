namespace {
struct ArcSource {
    Re3IndustryPoint start,end;
    uint32_t time,seed;
    float flash;
    bool strike;
};
struct ArcView {
    std::vector<ArcSource> active;
    rw::scene::SpriteTextureRef feather,spark;
};
std::shared_ptr<const ArcView> publishedArcs;
void RetireIndustryArcs() { std::atomic_store(&publishedArcs,std::shared_ptr<const ArcView>{}); }

using ArcMesh = rw::scene::ImmediateMesh;
struct ArcDraw final : rw::scene::ImmediateStream {
    enum Layer { Halo, Core, Endpoint };
    ArcSource source;
    CVector eye,right,up;
    Layer layer;
    bool feathered;

    static void Quad(ArcMesh& mesh,const CVector& a,const CVector& b,const CVector& c,const CVector& d,RwRGBA color)
    {
        auto first = uint16_t(mesh.vertices.size());
        for (int i : {0,1,2,0,2,3}) mesh.indices.push_back(uint16_t(first+i));
        auto vertex = [&](const CVector& p,float u,float v) {
            mesh.vertices.push_back({p.x,p.y,p.z,u,v,color.red,color.green,color.blue,color.alpha});
        };
        vertex(a,0,1); vertex(b,1,1); vertex(c,1,0); vertex(d,0,0);
    }
    void Ribbon(const std::array<Re3IndustryPoint,9>& points,float width,RwRGBA color,const Draw& draw) const
    {
        ArcMesh mesh;
        mesh.vertices.reserve(32);
        mesh.indices.reserve(48);
        for (unsigned j=1;j<points.size();++j) {
            const auto p=V(points[j-1]),q=V(points[j]);
            auto side=CrossProduct(q-p,eye-(p+q)*.5f);
            const float length=side.Magnitude();
            if (length<.0001f) continue;
            side*=width/length;
            Quad(mesh,p-side,p+side,q+side,q-side,color);
        }
        if (!mesh.indices.empty()) draw(mesh);
    }
    void Record(const Draw& draw) const override
    {
        const float distance=IndustryDistance(eye,V(source.start));
        if (distance>=Industrial().arcGeometry.range) return;
        const float fade=std::clamp((Industrial().arcGeometry.range-distance)/Industrial().arcGeometry.fade,0.f,1.f)*source.flash;
        if (layer==Endpoint) {
            const auto at=V(source.end)+CVector(0,0,Industrial().arcBranch.lift);
            const float size=source.strike?Industrial().arcBranch.strikeSize:Industrial().arcBranch.sparkSize;
            const auto h=right*size,v=up*size;
            ArcMesh mesh;
            Quad(mesh,at-h-v,at+h-v,at+h+v,at-h+v,ArcTint(Industrial().arcEnd,fade));
            draw(mesh);
            return;
        }
        const auto points=gta2k::IndustryArcPoints(source.start,source.end,source.time,source.seed);
        if (layer==Halo) {
            Ribbon(points,Industrial().arcGeometry.halo,ArcGlow(feathered,fade),draw);
            return;
        }
        if (distance<Industrial().arcBranch.range && source.strike && gta2k::ArcHash(source.seed)%3!=0) {
            auto end=source.end;
            end.x+=Industrial().arcBranch.x+float(gta2k::ArcHash(source.seed)%27)*Industrial().arcBranch.step;
            end.y-=Industrial().arcBranch.y;
            end.z+=Industrial().arcBranch.z;
            Ribbon(gta2k::IndustryArcPoints(points[5],end,source.time,source.seed+103u),Industrial().arcBranch.width,ArcTint(Industrial().arcFork,fade),draw);
        }
        Ribbon(points,Industrial().arcBranch.band,ArcTint(Industrial().arcBand,fade),draw);
        Ribbon(points,Industrial().arcGeometry.core,ArcTint(Industrial().arcCore,fade),draw);
    }
};
void DrawIndustryArcs(const ArcView& view)
{
    ArcRenderStates states;
    rw::Matrix identity;
    identity.setIdentity();
    for (const auto& arc : view.active) {
        for (auto layer : {ArcDraw::Halo,ArcDraw::Core,ArcDraw::Endpoint}) {
            auto shape = std::make_shared<ArcDraw>();
            shape->source=arc;
            shape->layer=layer;
            shape->eye=TheCamera.GetPosition();
            shape->right=TheCamera.GetRight();
            shape->up=TheCamera.GetUp();
            shape->feathered=bool(view.feather);
            const auto texture=layer==ArcDraw::Halo ? view.feather : layer==ArcDraw::Endpoint ? view.spark : nullptr;
            auto* live=rw::d3d11::LiveSpriteRaster(texture);
            RwRenderStateSet(rwRENDERSTATETEXTURERASTER,live);
            const bool submitted=texture ? rw::d3d11::SubmitTexturedImmediateShape(shape,identity,texture)
                                         : rw::d3d11::SubmitImmediateShape(shape,identity,false);
            if (submitted || (texture && !live)) continue;
            shape->Record([](const ArcMesh& mesh) {
                std::array<RwIm3DVertex,32> vertices{};
                for (size_t i=0;i<mesh.vertices.size();++i) {
                    const auto& v=mesh.vertices[i];
                    Vertex(vertices[i],CVector(v.x,v.y,v.z),v.u,v.v,{v.r,v.g,v.b,v.a});
                }
                if (RwIm3DTransform(vertices.data(),mesh.vertices.size(),nullptr,rwIM3D_VERTEXUV)) {
                    RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,const_cast<RwImVertexIndex*>(mesh.indices.data()),mesh.indices.size());
                    RwIm3DEnd();
                }
            });
        }
    }
}
}
