// Included inside CustomPipes after the pinned Neo declarations.
static void *gta2kSpecVertex,*gta2kSpecPixel,*gta2kEnvVertex,*gta2kEnvPixel;
static void *gta2kSphereVertex,*gta2kSpherePixel;
static rw::d3d9::ObjPipeline* gta2kSpherePipe;
static bool gta2kVehicleShaderAttempted;
static void Gta2kSphereRenderCB(rw::Atomic*,rw::d3d9::InstanceDataHeader*);
static void Gta2kVehicleLocalLights(rw::Atomic* atomic){
    Re3PipelineLight values[NUMPOINTLIGHTS]{};const unsigned count=CPointLights::NumLights<0?0u:unsigned(CPointLights::NumLights)>NUMPOINTLIGHTS?NUMPOINTLIGHTS:unsigned(CPointLights::NumLights);
    for(unsigned i=0;i<count;++i){const auto& l=CPointLights::aLights[i];const uint32_t type=l.type==CPointLights::LIGHT_POINT?0u:l.type==CPointLights::LIGHT_DIRECTIONAL?1u:2u;values[i]={type,{l.coors.x,l.coors.y,l.coors.z},{l.dir.x,l.dir.y,l.dir.z},l.radius,{l.red,l.green,l.blue}};}
    const auto* bounds=atomic->getWorldBoundingSphere();const float centre[]={bounds->center.x,bounds->center.y,bounds->center.z};Re3PipelineLights lights{sizeof(lights)};
    Re3PipelineSelectLights(centre,bounds->radius,values,count,&lights);
    rw::d3d::d3ddevice->SetPixelShaderConstantF(14,&lights.positions[0][0],8);
    rw::d3d::d3ddevice->SetPixelShaderConstantF(22,&lights.colours[0][0],8);
    rw::d3d::d3ddevice->SetPixelShaderConstantF(30,&lights.directions[0][0],8);
    float params[]={float(lights.count),0,0,0};rw::d3d::d3ddevice->SetPixelShaderConstantF(38,params,1);
}
static void* Re3CreatePipelineShader(unsigned id,bool vertex){const auto code=Re3PipelineShaderCode(id);if(!code.bytes || code.length<8 || code.length%4)return nil;return vertex?rw::d3d::createVertexShader((void*)code.bytes):rw::d3d::createPixelShader((void*)code.bytes);}
static void Gta2kCreateVehicleShaders(){
    // RenderWare can initialise before the campaign .val has its shader service.
    // Retry on the first real vehicle or probe draw once the service is ready.
    if(gta2kVehicleShaderAttempted || !Re3PipelineShaderCode(0).bytes)return;
    gta2kVehicleShaderAttempted=true;
    gta2kSpecVertex=Re3CreatePipelineShader(0,true);
    gta2kSpecPixel=Re3CreatePipelineShader(1,false);
    gta2kEnvVertex=Re3CreatePipelineShader(2,true);
    gta2kEnvPixel=Re3CreatePipelineShader(3,false);
    gta2kSphereVertex=Re3CreatePipelineShader(4,true);
    gta2kSpherePixel=Re3CreatePipelineShader(5,false);
    if(!gta2kSpherePipe && gta2kSphereVertex && gta2kSpherePixel){
        gta2kSpherePipe=rw::d3d9::ObjPipeline::create();
        if(!gta2kSpherePipe)return;
        gta2kSpherePipe->instanceCB=rw::d3d9::defaultInstanceCB;
        gta2kSpherePipe->uninstanceCB=rw::d3d9::defaultUninstanceCB;
        gta2kSpherePipe->renderCB=Gta2kSphereRenderCB;
    }
}
static void Gta2kDestroyVehicleShaders(){
    gta2kVehicleShaderAttempted=false;
    if(gta2kSpherePipe)gta2kSpherePipe->destroy();gta2kSpherePipe=nil;
    if(gta2kSphereVertex)rw::d3d::destroyVertexShader(gta2kSphereVertex);
    if(gta2kSpherePixel)rw::d3d::destroyPixelShader(gta2kSpherePixel);
    gta2kSphereVertex=gta2kSpherePixel=nil;
    if(gta2kSpecVertex)rw::d3d::destroyVertexShader(gta2kSpecVertex);
    if(gta2kSpecPixel)rw::d3d::destroyPixelShader(gta2kSpecPixel);
    if(gta2kEnvVertex)rw::d3d::destroyVertexShader(gta2kEnvVertex);
    if(gta2kEnvPixel)rw::d3d::destroyPixelShader(gta2kEnvPixel);
    gta2kSpecVertex=gta2kSpecPixel=gta2kEnvVertex=gta2kEnvPixel=nil;
}
struct Gta2kVehicleBlendState {
    rw::uint32 source=rw::GetRenderState(rw::SRCBLEND),destination=rw::GetRenderState(rw::DESTBLEND);
    rw::uint32 write=rw::GetRenderState(rw::ZWRITEENABLE),alpha=rw::GetRenderState(rw::VERTEXALPHA);
    rw::uint32 alphaFunction=rw::GetRenderState(rw::ALPHATESTFUNC);
    ~Gta2kVehicleBlendState(){
        rw::SetRenderState(rw::SRCBLEND,source);rw::SetRenderState(rw::DESTBLEND,destination);
        rw::SetRenderState(rw::ZWRITEENABLE,write);rw::SetRenderState(rw::VERTEXALPHA,alpha);
        rw::SetRenderState(rw::ALPHATESTFUNC,alphaFunction);
    }
};
static bool Gta2kVehicleRenderD3D9(rw::Atomic* atomic,rw::d3d9::InstanceDataHeader* header){
    using namespace rw;using namespace rw::d3d;using namespace rw::d3d9;
    const bool spec=VehiclePipeSwitch==VEHICLEPIPE_SPEC;
    const bool env=VehiclePipeSwitch==VEHICLEPIPE_ENV;
    if(!spec && !env)return false;
    Gta2kCreateVehicleShaders();
    // Do not sample the reflection raster while rendering into that raster.
    const auto flags=atomic->geometry->flags;
    if(bRenderingEnvMap || !(flags&Geometry::NORMALS) || !(flags&Geometry::LIGHT) ||
        (spec && (!gta2kSpecVertex || !gta2kSpecPixel)) ||
        (env && (!gta2kEnvVertex || !gta2kEnvPixel || !gta2kSpherePipe || !EnvMapTex))){
        matFXGlobals.pipelines[rw::platform]->render(atomic);return true;
    }
    Gta2kVehicleBlendState saved;
    // Spec retains the native MatFX base/reflection pass unchanged.
    if(spec)matFXGlobals.pipelines[rw::platform]->render(atomic);
    setStreamSource(0,header->vertexStream[0].vertexBuffer,0,header->vertexStream[0].stride);
    setIndices(header->indexBuffer);setVertexDeclaration(header->vertexDeclaration);
    lightingCB_Shader(atomic);uploadMatrices(atomic->getFrame()->getLTM());
    const auto eye=rw::engine->currentCamera->getFrame()->getLTM()->pos;
    float eye4[]={eye.x,eye.y,eye.z,1};
    d3ddevice->SetVertexShaderConstantF(59,eye4,1);
    const float specularity=VehicleSpecularity*Re3EffectsAlphaVehicleSpecularity();
    const float shininess=VehicleShininess*Re3EffectsAlphaVehicleShininess();
    const char* frame=GetFrameNodeName(RpAtomicGetFrame(atomic));
    const bool glazing=frame && (!strncmp(frame,"windscreen",10) || !strncmp(frame,"door_",5) || !strncmp(frame,"chassis",7));
    const bool bumper=frame && (!strncmp(frame,"bump_front",10) || !strncmp(frame,"bump_rear",9));
    if(spec){
        setVertexShader(gta2kSpecVertex);setPixelShader(gta2kSpecPixel);
        const auto direction=pDirect->getFrame()->getLTM()->at;
        float d[]={direction.x,direction.y,direction.z,0};
        d3ddevice->SetVertexShaderConstantF(61,d,1);
        SetRenderState(SRCBLEND,BLENDONE);SetRenderState(DESTBLEND,BLENDONE);
        SetRenderState(ZWRITEENABLE,FALSE);SetRenderState(VERTEXALPHA,TRUE);
        SetRenderState(ALPHATESTFUNC,ALPHAALWAYS);
    }else{
        setVertexShader(gta2kEnvVertex);setPixelShader(gta2kEnvPixel);
        float colours[5][4]{},directions[5][4]{};
        const auto tint=SpecColor.Get();
        for(int i=0;i<5;++i){
            auto* light=i==0?pDirect:pExtraDirectionals[i-1];
            if(!(light->getFlags()&rw::Light::LIGHTATOMICS))continue;
            const auto d=light->getFrame()->getLTM()->at;
            colours[i][0]=light->color.red*tint.r;colours[i][1]=light->color.green*tint.g;colours[i][2]=light->color.blue*tint.b;
            directions[i][0]=d.x;directions[i][1]=d.y;directions[i][2]=d.z;
        }
        d3ddevice->SetPixelShaderConstantF(1,eye4,1);
        d3ddevice->SetPixelShaderConstantF(4,&colours[0][0],5);
        d3ddevice->SetPixelShaderConstantF(9,&directions[0][0],5);
        d3ddevice->SetVertexShaderConstantF(61,&directions[0][0],1);
        float mainColour[]={pDirect->color.red,pDirect->color.green,pDirect->color.blue,0};
        if(!(pDirect->getFlags()&rw::Light::LIGHTATOMICS))mainColour[0]=mainColour[1]=mainColour[2]=0;
        d3ddevice->SetVertexShaderConstantF(62,mainColour,1);
        Gta2kVehicleLocalLights(atomic);
        float vertexParameters[]={flags&Geometry::PRELIT?1.f:0.f,1.f,0,0};
        d3ddevice->SetVertexShaderConstantF(60,vertexParameters,1);
        d3d::setTexture(1,EnvMapTex);
        d3d::setTexture(2,EnvMaskTex?EnvMaskTex:gpWhiteTexture);
        SetRenderState(SRCBLEND,BLENDONE);SetRenderState(DESTBLEND,BLENDINVSRCALPHA);
    }
    for(uint32 i=0;i<header->numMeshes;++i){
        auto* inst=&header->inst[i];auto* m=inst->material;
        if(m->color.alpha==0)continue;
        const auto plan=Re3PipelineMaterialPlan(m->surfaceProps.specular,shininess,specularity);
        const float reflective=plan.reflective;
        if(spec && reflective==0)continue;
        setMaterial(flags,m->color,m->surfaceProps);
        d3d::setTexture(0,m->texture?m->texture:gpWhiteTexture);
        if(spec){
            // III stores reflection eligibility/strength here, rather than
            // SA's separately authored specular plugin coefficient.
            const float strength=plan.parameters[1];
            float highlight[]={pDirect->color.red*strength,pDirect->color.green*strength,pDirect->color.blue*strength,0};
            d3ddevice->SetVertexShaderConstantF(60,highlight,1);
        }else{
            const char* texture=m->texture?m->texture->name:"";
            const bool intact=!Re3PipelineWreckRendering;
            // Legacy glass shares door and chassis atomics with opaque trim.
            // Require its authored translucent, reflective material. The
            // shared lamp atlases are opaque dielectric lenses.
            const bool pane=intact && glazing && m->color.alpha<240 && reflective>0;
            const bool lens=intact && (!_stricmp(texture,"carlites64a") || !_stricmp(texture,"carlitesb64a"));
            // Reviewed bumper materials on the Beamer and Reliant variants.
            const bool metal=intact && bumper && (!_stricmp(texture,"rdbeamer00") || !_stricmp(texture,"rdreliant04"));
            const auto* params=plan.parameters;
            const float response[][4]={
                {metal?(std::max)(params[0],.21f):params[0],metal?(std::max)(params[1],.075f):params[1],
                 metal?24.f:params[2],metal?.12f:params[3]},
                {pane?1.f:lens?.42f:0.f,0,0,0}};
            d3ddevice->SetPixelShaderConstantF(2,&response[0][0],2);
            SetRenderState(VERTEXALPHA,inst->vertexAlpha || m->color.alpha!=255);
        }
        drawInst(header,inst);
    }
    d3d::setTexture(1,nil);
    d3d::setTexture(2,nil);
    return true;
}

static rw::RGBA gta2kSphereSky;
static Re3PipelineCapture re3Capture;
static CVector gta2kSphereOrigin;
static const WaterPlanarCapture* waterPlanarCapture;
static bool waterWindowOverlay;
static CVector waterWindowTint(1.f,1.f,1.f);
static CEntity* waterFacade;
static float waterFacadeNight;
static void Gta2kSphereRenderCB(rw::Atomic* atomic,rw::d3d9::InstanceDataHeader* header){
    using namespace rw;using namespace rw::d3d;using namespace rw::d3d9;
    setStreamSource(0,header->vertexStream[0].vertexBuffer,0,header->vertexStream[0].stride);
    setIndices(header->indexBuffer);setVertexDeclaration(header->vertexDeclaration);
    lightingCB_Shader(atomic);uploadMatrices(atomic->getFrame()->getLTM());
    setVertexShader(waterPlanarCapture?waterPlanarCapture->vertex:gta2kSphereVertex);
    setPixelShader(waterPlanarCapture?waterPlanarCapture->pixel:gta2kSpherePixel);
    const auto& origin=gta2kSphereOrigin;
    float origin4[]={origin.x,origin.y,origin.z,1};d3ddevice->SetVertexShaderConstantF(59,origin4,1);
    const auto flags=atomic->geometry->flags;
    float vertexParams[]={flags&Geometry::PRELIT?1.f:0.f,flags&Geometry::LIGHT?1.f:0.f,
                          waterWindowOverlay?1.f:0.f,0};
    d3ddevice->SetVertexShaderConstantF(60,vertexParams,1);
    if(waterWindowOverlay){
        const float tint[]={waterWindowTint.x,waterWindowTint.y,waterWindowTint.z,0};
        d3ddevice->SetVertexShaderConstantF(65,tint,1);
    }
    float sky[]={gta2kSphereSky.red/255.f,gta2kSphereSky.green/255.f,gta2kSphereSky.blue/255.f,1};
    d3ddevice->SetPixelShaderConstantF(1,sky,1);
    for(uint32 i=0;i<header->numMeshes;++i){
        auto* inst=&header->inst[i];auto* m=inst->material;
        if(!m->color.alpha)continue;
        setMaterial(flags,m->color,m->surfaceProps);
        d3d::setTexture(0,m->texture?m->texture:gpWhiteTexture);
        Texture* dual=nil;
        if(LightmapEnable && MatFX::getEffects(m)==MatFX::DUAL)dual=MatFX::get(m)->getDualTexture();
        d3d::setTexture(1,dual?dual:gpWhiteTexture);
        float params[]={dual?WorldLightmapBlend.Get()*LightmapMult:0.f,0,0,0};
        d3ddevice->SetPixelShaderConstantF(2,params,1);
        if(waterFacadeNight>0.f)Re3PixelFacadeMaterial(m->texture,waterFacade,waterFacadeNight);
        SetRenderState(VERTEXALPHA,inst->vertexAlpha || m->color.alpha!=255);
        drawInst(header,inst);
    }
    d3d::setTexture(1,nil);
}
template<class Pool> static void RenderProbePool(Pool* pool,const CVector& origin,RwCamera* camera){
    if(!pool)return;
    const auto& eye=RwFrameGetLTM(RwCameraGetFrame(camera))->pos;
    const auto distanceOrigin=waterPlanarCapture?CVector(eye.x,eye.y,eye.z):origin;
    for(int i=0;i<pool->GetSize();++i){
        CEntity* entity=pool->GetSlot(i);
        if(!entity || !entity->bIsVisible)continue;
        if(waterPlanarCapture && !entity->m_rwObject)continue;
        if(!waterPlanarCapture && entity->bIsBIGBuilding)continue;
        const auto centre=entity->GetBoundCentre();
        const float radius=entity->GetBoundRadius();
        const float limit=re3Capture.distance+radius;
        CVector projected=centre;
        if(waterPlanarCapture){
            if(centre.z+radius<origin.z)continue;
            projected.z=2.f*origin.z-centre.z;
        }
        if((projected-distanceOrigin).MagnitudeSqr()>limit*limit)continue;
        if(waterPlanarCapture){
            const RwSphere bounds{{projected.x,projected.y,projected.z},radius};
            if(RwCameraFrustumTestSphere(camera,&bounds)==rwSPHEREOUTSIDE)continue;
            auto* model=CModelInfo::GetModelInfo(entity->GetModelIndex());
            if(model->GetModelType()==MITYPE_TIME){
                auto* timed=static_cast<CTimeModelInfo*>(model);
                if(!CClock::GetIsTimeInRange(timed->GetTimeOn(),timed->GetTimeOff()))continue;
            }
            waterWindowOverlay=Re3PixelIsWindowOverlay(entity);
            if(waterWindowOverlay)waterWindowTint=Re3PixelWindowTint(entity);
            waterFacade=waterWindowOverlay?nullptr:entity;
        }
        // Use only already streamed assets, with no reflection-driven loads.
        if(!entity->m_rwObject && CModelInfo::GetModelInfo(entity->GetModelIndex())->GetRwObject())entity->CreateRwObject();
        if(!entity->m_rwObject)continue;
        if(RwObjectGetType(entity->m_rwObject)==rpATOMIC)
            gta2kSpherePipe->render((rw::Atomic*)entity->m_rwObject);
        else if(RwObjectGetType(entity->m_rwObject)==rpCLUMP){
            auto* clump=(rw::Clump*)entity->m_rwObject;
            FORLIST(link,clump->atomics){
                auto* atomic=rw::Atomic::fromClump(link);
                if(waterPlanarCapture && waterPlanarCapture->vehiclesOnly &&
                   !(RpAtomicGetFlags(atomic)&rpATOMICRENDER))continue;
                gta2kSpherePipe->render(atomic);
            }
        }
    }
    waterWindowOverlay=false;
    waterFacade=nullptr;
}
static bool RenderEnvironmentProbe(RwCamera* camera,const CVector& origin,bool water,const WaterPlanarCapture* planar=nullptr){
    Gta2kCreateVehicleShaders();
    const bool vehicles=planar && planar->vehiclesOnly;
    // The local plane uses its own shader pair even without vehicle paint.
    if(vehicles && !gta2kSpherePipe){
        gta2kSpherePipe=rw::d3d9::ObjPipeline::create();
        if(gta2kSpherePipe){
            gta2kSpherePipe->instanceCB=rw::d3d9::defaultInstanceCB;
            gta2kSpherePipe->uninstanceCB=rw::d3d9::defaultUninstanceCB;
            gta2kSpherePipe->renderCB=Gta2kSphereRenderCB;
        }
    }
    if(!gta2kSpherePipe || !camera || (!planar && (!gta2kSphereVertex || !gta2kSpherePixel)))return false;
    re3Capture=Re3PipelineCapturePlan(CTimeCycle::GetSkyTopRed(),CTimeCycle::GetSkyTopGreen(),CTimeCycle::GetSkyTopBlue());
    if(!vehicles && re3Capture.distance<=0)return false;
    if(planar)re3Capture.distance=planar->range;
    if(water) RwCameraEndUpdate(Scene.camera);
    Gta2kVehicleBlendState blendState;
    const auto cull=rw::GetRenderState(rw::CULLMODE),fog=rw::GetRenderState(rw::FOGENABLE);
    const auto test=rw::GetRenderState(rw::ALPHATESTREF),depth=rw::GetRenderState(rw::ZTESTENABLE);
    auto* boundRaster=rw::GetRenderStatePtr(rw::TEXTURERASTER);
    gta2kSphereOrigin=origin;
    auto* frame=camera->getFrame();
    if(planar){
        RwMatrix pose=*RwFrameGetLTM(RwCameraGetFrame(Scene.camera));
        frame->transform(&pose,rw::COMBINEREPLACE);
        RwV2d window=*RwCameraGetViewWindow(Scene.camera);
        window.x*=1.12f;window.y*=1.12f;
        RwCameraSetViewWindow(camera,&window);
        RwCameraSetViewOffset(camera,RwCameraGetViewOffset(Scene.camera));
        RwCameraSetNearClipPlane(camera,RwCameraGetNearClipPlane(Scene.camera));
        RwCameraSetFarClipPlane(camera,planar->range);
    }else{
        rw::Matrix pose=frame->matrix;
        pose.pos=origin;
        frame->transform(&pose,rw::COMBINEREPLACE);
    }
    gta2kSphereSky={uint8(re3Capture.sky[0]),uint8(re3Capture.sky[1]),uint8(re3Capture.sky[2]),
                   water?uint8(0):uint8(re3Capture.sky[3])};
    if(planar)gta2kSphereSky={0,0,0,0};
    camera->clear(&gta2kSphereSky,rwCAMERACLEARZ|rwCAMERACLEARIMAGE);
    if(!RwCameraBeginUpdate(camera)){
        if(water) RwCameraBeginUpdate(Scene.camera);
        return false;
    }
    bRenderingEnvMap=true;
    rw::SetRenderState(rw::CULLMODE,rw::CULLNONE);rw::SetRenderState(rw::FOGENABLE,FALSE);
    rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);
    rw::SetRenderState(rw::ZWRITEENABLE,TRUE);rw::SetRenderState(rw::ZTESTENABLE,TRUE);
    rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAGREATEREQUAL);rw::SetRenderState(rw::ALPHATESTREF,re3Capture.alpha_reference);
    waterPlanarCapture=planar;
    if(planar){
        rw::RawMatrix viewProjection{};
        rw::RawMatrix::mult(&viewProjection,&camera->devView,&camera->devProj);
        rw::d3d::d3ddevice->SetVertexShaderConstantF(61,reinterpret_cast<const float*>(&viewProjection),4);
    }
    if(vehicles){
        RenderProbePool(CPools::GetVehiclePool(),origin,camera);
    }else{
        const float hour=CClock::GetHours()+CClock::GetMinutes()/60.f;
        const float windowNight=Clamp((hour<12.f?6.5f-hour:hour-18.f)*2.f,0.f,1.f);
        Re3PixelFacadeAtlasScope atlas(planar && windowNight>0 && Re3PixelUsesSurface());
        waterFacadeNight=atlas.active?windowNight:0.f;
        if(planar)Re3PixelFacadeMaterial(nullptr,nullptr,0);
        RenderProbePool(CPools::GetBuildingPool(),origin,camera);
        RenderProbePool(CPools::GetTreadablePool(),origin,camera);
        waterFacadeNight=0.f;
    }
    if(planar && !vehicles)Re3DrawWaterReflectionCoronas(camera,planar->level,planar->range);
    waterPlanarCapture=nullptr;
    bRenderingEnvMap=false;RwCameraEndUpdate(camera);RwCameraBeginUpdate(Scene.camera);
    rw::SetRenderState(rw::CULLMODE,cull);rw::SetRenderState(rw::FOGENABLE,fog);
    rw::SetRenderState(rw::ALPHATESTREF,test);rw::SetRenderState(rw::ZTESTENABLE,depth);
    if(water)rw::SetRenderStatePtr(rw::TEXTURERASTER,boundRaster);
    return true;
}
bool Re3PipelineSphereRender(){
    return EnvMapTex && RenderEnvironmentProbe(EnvMapCam,FindPlayerCoors(),false);
}

bool Re3PipelineWaterSphereRender(RwCamera* camera,const CVector& origin){
    return RenderEnvironmentProbe(camera,origin,true);
}

bool Re3PipelineWaterPlanarRender(RwCamera* camera,const WaterPlanarCapture& capture){
    return RenderEnvironmentProbe(camera,CVector(0.f,0.f,capture.level),true,&capture);
}
