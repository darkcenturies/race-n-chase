// The stock player already has a rolling door animation. Delay its start,
// leaving the callback, seat ownership and locking rules to the engine.
bool SkipClose(CVehicle* car, CPed* ped)
{
    if(!car || !ped || !ped->IsPlayer() || !Active(*car) || !Config().skip ||
       CPad::GetPad(0)->GetAccelerate() <= 25) return false;
    Track(*car).holdDoor = Config().close;
    return true;
}
bool WaitForDoor(CVehicle* car,bool stock)
{
    if(!car || !Active(*car) || !Config().close || !PlayerCar(*car)) return stock;
    auto& s = Track(*car);
    if(!CloseAfterCoast(s.coast,car->m_vecMoveSpeed.MagnitudeSqr() > .0004f,
                        CPad::GetPad(0)->GetAccelerate() < 15,SecondsMs())) return true;
    s.holdDoor = false;
    return false;
}
static void DoorDetent(CAutomobile& car, eDoors door)
{
    if(door != DOOR_FRONT_LEFT || !Active(car) || !PlayerCar(car) ||
       !Track(car).holdDoor || car.m_nGettingOutFlags) return;
    auto& hinge = car.Doors[door];
    // Resist the stock inertial slam only for an intentionally skipped close.
    if(hinge.GetAngleOpenRatio() < .32f) {
        hinge.Open(.32f);
        hinge.m_fAngVel = 0;
    }
}

bool BeginEscape(CVehicle* vehicle,CPed* ped)
{
    if(!vehicle || !ped || !ped->IsPlayer() || !Active(*vehicle) || !Config().exit ||
       vehicle->pDriver != ped || vehicle->GetUp().z < .5f || vehicle->bIsBus ||
       vehicle->IsRoomForPedToLeaveCar(CAR_DOOR_LF,nil) ||
       vehicle->IsRoomForPedToLeaveCar(CAR_DOOR_RF,nil)) return false;
    auto& car = *static_cast<CAutomobile*>(vehicle);
    if(!car.m_aCarNodes[CAR_WINDSCREEN]) return false;
    // Land on the bonnet's collision surface instead of the roof height.
    auto& model = *car.GetColModel();
    const auto& box = model.boundingBox;
    const auto& matrix = car.GetMatrix();
    const float y = box.max.y*.56f;
    const CColLine line(matrix*CVector(0,y,box.max.z+.1f),matrix*CVector(0,y,box.min.z));
    CColPoint hit;
    float distance = 1.f;
    if(!CCollision::ProcessLineOfSight(line,matrix,model,hit,distance,false)) return false;
    const auto landing = hit.point + CVector(0,0,FEET_OFFSET);
    if(CWorld::TestSphereAgainstWorld(landing,.38f,&car,true,true,false,true,true,false)) return false;
    if(car.Damage.GetPanelStatus(VEHPANEL_WINDSCREEN) != PANEL_STATUS_MISSING) {
        if(!Config().glass) return false;
        car.Damage.SetPanelStatus(VEHPANEL_WINDSCREEN,PANEL_STATUS_MISSING);
        car.SetPanelDamage(CAR_WINDSCREEN,VEHPANEL_WINDSCREEN,true);
    }
    auto& s = Track(car);
    s.landing = Invert(matrix)*landing;
    s.escapeStart = Invert(car.GetMatrix()) * ped->GetPosition();
    s.escape = ped;
    return true;
}
bool Escape(CVehicle* car, CPed* ped, float t)
{
    auto it = cars.find(car);
    if(!car || it == cars.end() || it->second.escape != ped) return false;
    t = Unit(t);
    const auto start = car->GetMatrix()*it->second.escapeStart;
    const auto top = car->GetMatrix()*CVector(0,.78f,car->GetColModel()->boundingBox.max.z+.66f);
    ped->SetPosition(start*((1-t)*(1-t)) + top*(2*t*(1-t)) + (car->GetMatrix()*it->second.landing)*(t*t));
    ped->m_fRotationCur = ped->m_fRotationDest = car->GetForward().Heading();
    return true;
}
bool FinishEscape(CVehicle* car,CPed* ped)
{
    if(!Escape(car,ped,1.f)) return false;
    Track(*car).escape = nullptr;
    return true;
}

static const int nodes[] = {CAR_BONNET,CAR_BOOT,CAR_DOOR_LF,CAR_DOOR_RF,CAR_DOOR_LR,CAR_DOOR_RR};
static bool OpenPanel(CAutomobile& car,int d)
{
    return car.m_aCarNodes[nodes[d]] && car.Damage.GetDoorStatus(eDoors(d)) != DOOR_STATUS_MISSING &&
           Abs(car.Doors[d].m_fAngle-car.Doors[d].RetAngleWhenClosed()) > .065f;
}

// Temporary contact volumes follow the actual hinged node. Use only a
// sphere list for A and let the existing collision response resolve B.
// Never allocate planes for a stack model or modify the shared COL.
int PanelContacts(CEntity* owner,CEntity* other,CColModel& target,CColPoint* points,int count,bool reverse)
{
    auto* v = Automobile(owner);
    if(!v || !Config().solid || !v->m_rwObject || !other || count >= MAX_COLLISION_POINTS ||
       v->m_nGettingInFlags || v->m_nGettingOutFlags || v->pDriver == other) return count;
    auto& car = *static_cast<CAutomobile*>(v);
    CColSphere spheres[30];
    int total = 0;
    const auto& box = car.GetColModel()->boundingBox;
    for(int d=0;d<6;d++) {
        if(!OpenPanel(car,d)) continue;
        CMatrix hinge(RwFrameGetMatrix(car.m_aCarNodes[nodes[d]]));
        const int parts[] = {CAR_PIECE_BONNET,CAR_PIECE_BOOT,CAR_PIECE_DOOR_LF,CAR_PIECE_DOOR_RF,
                             CAR_PIECE_DOOR_LR,CAR_PIECE_DOOR_RR};
        const bool lid = d < 2;
        const float reach = lid ? Max(.35f,Min(1.65f,(d==0 ? box.max.y : -box.min.y)*.52f)) :
                                 Min(1.3f,(box.max.y-box.min.y)*.235f);
        const float direction = lid ? (hinge.GetPosition().y < (d==0 ? box.max.y*.65f : box.min.y*.65f) ? 1.f : -1.f) : -1.f;
        for(int k=0;k<5;k++) {
            const float across = lid ? (k%3-1)*box.max.x*.65f : 0;
            const float along = lid ? (k<3 ? .85f : .45f) : (.18f+.19f*k);
            const auto p = hinge*CVector(across,direction*reach*along,0);
            spheres[total++].Set(lid ? .26f : .19f,p,SURFACE_CAR,parts[d]);
        }
    }
    if(!total) return count;
    CColModel moving;
    moving.ownsCollisionVolumes = false;
    // Broad phase tests B's spheres against A's box in the reverse pass.
    const float extent = car.GetBoundRadius()+1.8f;
    moving.boundingSphere.Set(extent,CVector(0,0,0));
    moving.boundingBox.min = CVector(-extent,-extent,-extent);
    moving.boundingBox.max = CVector(extent,extent,extent);
    moving.spheres = spheres;
    moving.numSpheres = total;
    CColPoint hits[MAX_COLLISION_POINTS];
    int n = CCollision::ProcessColModels(car.GetMatrix(),moving,other->GetMatrix(),target,hits,nil,nil);
    for(int j=0;j<n && count<MAX_COLLISION_POINTS;j++) {
        auto& hit = hits[j];
        if(reverse) {
            hit.normal *= -1.f;
            const auto part = hit.pieceA, material = hit.surfaceA;
            hit.pieceA = hit.pieceB; hit.surfaceA = hit.surfaceB;
            hit.pieceB = part; hit.surfaceB = material;
        }
        points[count++] = hit;
    }
    return count;
}

static void Tick(CAutomobile& car)
{
    if(!Active(car) || car.GetStatus()==STATUS_WRECKED) return;
    auto& s = Track(car);
    const float ms = SecondsMs();
    const float speed = car.m_vecMoveSpeed.Magnitude();
    s.kick = Max(0.f,s.kick-ms*.0029f);
    if(!OpenPanel(car,DOOR_FRONT_LEFT) && !s.holdDoor) s.coast = 0;
    if(!PlayerCar(car)) { s.burnout = false; s.spin = 0; }
    const auto& cfg = Config();
    const bool safe = CanIgnite(car);
    s.heat = Unit(s.heat + ms*(car.bEngineOn ? .000028f + .00010f*Abs(car.m_fGasPedal) : -.000025f));
    if(!safe) s.fuel = 0;
    if(safe && cfg.heat && !car.bNotDamagedUpsideDown && car.m_fHealth >= 250.f)
        car.m_fHealth = Max(249.f,car.m_fHealth-Burn(s.heat,car.GetUp().z < -.56f,ms));
    bool ignite = false;
    if(s.fuel) {
        s.fuel += ms;
        ignite = s.fuel > 3600.f;
    }
    for(int i=0;i<4;i++) {
        const bool punctured = cfg.flat && car.Damage.GetWheelStatus(i)==WHEEL_STATUS_BURST;
        if(s.tyres[i].update(punctured,speed>.048f && car.m_aWheelTimer[i]>0.f,
                             cfg.tyreFire && safe,ms)) ignite = true;
    }
    if(ignite && car.m_fHealth >= 250.f) car.m_fHealth = 249.f;
}
static void Flame(CAutomobile& car,const CVector& at,float size)
{
    const auto now = CTimer::GetTimeInMilliseconds();
    const float noise = Sin(now*.022f+at.y*2.7f);
    const auto p = at + car.GetForward()*(noise*.08f);
    const auto velocity = car.m_vecMoveSpeed*.48f+CVector(0,0,.029f+noise*.01f);
    auto* flame = CParticle::AddParticle(PARTICLE_CARFLAME,p,velocity,nil,size*(1.f+.26f*noise));
    if(flame) {
        if(Re3PixelUsesSurface() && !Gta2kReferenceFireProfile(PARTICLE_CARFLAME))
            Re3PixelFireParticle(flame,true,false);
        flame->m_nTimeWhenWillBeDestroyed = Min(flame->m_nTimeWhenWillBeDestroyed,now+240u);
    }
    if(noise > .36f) CParticle::AddParticle(PARTICLE_CARFLAME_SMOKE,p,velocity,nil,.27f);
}
static bool Scrapes(uint8 surface)
{
    switch(surface) {
    case SURFACE_DEFAULT: case SURFACE_TARMAC: case SURFACE_PAVEMENT:
    case SURFACE_CONCRETE_BEACH: case SURFACE_THICK_METAL_PLATE:
    case SURFACE_GIRDER: case SURFACE_CONTAINER: return true;
    default: return false;
    }
}

static void RimSparks(CAutomobile& car, State& s, uint32 now)
{
    if(!Config().flat || !Config().sparks || car.GetStatus()==STATUS_SIMPLE ||
       car.bIsInWater || now == s.sparkTick) return;
    const auto* col = car.GetColModel();
    if(!col->lines || col->numLines < 4) return;
    const float ms = float(uint32(now-s.sparkTick));
    s.sparkTick = now;
    for(int i=0;i<4;i++) {
        auto& tyre = s.tyres[i];
        if(!tyre.flat) continue;
        const auto& hit = car.m_aWheelColPoints[i];
        // The wheel timer includes grace frames in the air. Require an
        // actual suspension hit, with a hard surface facing the wheel.
        const bool touching = car.Damage.GetWheelStatus(i)==WHEEL_STATUS_BURST &&
            car.m_aWheelTimer[i]>0.f && car.m_aSuspensionSpringRatioPrev[i]<1.f &&
            hit.normal.z>.45f && Scrapes(hit.surfaceB);
        if(!touching) { tyre.scrape(false,0.f,0.f,ms); continue; }
        const auto& n = hit.normal;
        const auto velocity = car.GetSpeed(hit.point-car.GetPosition());
        const auto tangent = velocity - n*DotProduct(n,velocity);
        const float speed = tangent.Magnitude();
        const int bursts = tyre.scrape(true,speed,Config().sparks,ms);
        if(!bursts) continue;
        // A brief fan of chips instead of a regularly spaced dotted trail.
        const int count = bursts * (2 + int(Draw()*1.9f));
        // III shares one damage slot and one collision line between the
        // rear and middle wheels. Split the spray without doubling its rate.
        const int middle = i==CARWHEEL_REAR_LEFT ? CAR_WHEEL_LM : CAR_WHEEL_RM;
        const auto tandem = (i&1) ? car.m_aCarNodes[middle] : nullptr;
        // Project the current hub onto the last contact plane. Reusing the
        // old hit directly leaves a gap behind a moving wheel.
        auto hub = col->lines[i].p0;
        if(tandem && Draw()<.5f) {
            const CMatrix frame(RwFrameGetMatrix(tandem));
            hub.x = frame.GetPosition().x;
            hub.y = frame.GetPosition().y;
        }
        hub.z = car.m_aWheelPosition[i];
        hub = car.GetMatrix()*hub;
        const auto patch = hub - n*DotProduct(n,hub-hit.point);
        const auto out = (car.GetRight()-n*DotProduct(n,car.GetRight()))*(i<2 ? -1.f : 1.f);
        for(int j=0;j<count;j++) {
            const auto origin = patch + n*.016f + out*(.038f+.048f*Draw()) - tangent*(.08f+.32f*Draw());
            const auto direction = tangent*(.13f+.27f*Draw()) + out*(.009f+.035f*Draw()) + n*(.007f+.023f*Draw());
            const auto colour = RwRGBA{255,uint8(154+80*Draw()),uint8(52+64*Draw()),255};
            auto* spark = CParticle::AddParticle(PARTICLE_SPARK_SMALL,origin,direction,nil,
                                .004f+.003f*Draw(),colour,0,0,0,62+int(61*Draw()));
            // The generic spark profile adds random velocity large enough
            // to throw a rim spark through the door. Keep this spray low.
            if(spark) spark->m_vecVelocity = direction;
        }
    }
}

static void Effects(CAutomobile& car)
{
    if(!Active(car) || car.GetStatus()==STATUS_WRECKED || !car.m_rwObject) return;
    auto& s = Track(car);
    const auto& cfg = Config();
    auto& box = car.GetColModel()->boundingBox;
    if(cfg.light) {
        for(int d=2;d<6;d++) if(OpenPanel(car,d)) {
            const auto p = car.GetMatrix()*CVector(0,0,box.max.z-.18f);
            CPointLights::AddLight(CPointLights::LIGHT_POINT,p,CVector(0,0,0),1.38f,
                                   .95f,.72f,.42f,CPointLights::FOG_NONE,true);
            break;
        }
    }
    const uint32 now = CTimer::GetTimeInMilliseconds();
    if((TheCamera.GetPosition()-car.GetPosition()).MagnitudeSqr()>85.f*85.f) return;
    RimSparks(car,s,now);
    if(uint32(now-s.effectTick)<43) return;
    s.effectTick = now;
    const float speed = car.m_vecMoveSpeed.Magnitude();
    const auto engine = car.GetMatrix()*CVector(0,box.max.y*.63f,box.max.z*.31f);
    if(cfg.smoke && car.m_fHealth<660.f && !car.bIsInWater) {
        const float size = cfg.smoke*(.16f+.45f*Unit((660.f-car.m_fHealth)/410.f));
        CParticle::AddParticle(PARTICLE_ENGINE_SMOKE,engine,CVector(0,0,.043f)+car.m_vecMoveSpeed*.14f,nil,size);
    }
    if(s.fuel) {
        const auto cap = car.GetMatrix()*s.cap;
        const float phase = Unit(s.fuel/3600.f);
        Flame(car,cap,.21f+.15f*phase);
        // Trace the sill below the doors, climbing the front wing toward the bay.
        const CVector sill(s.cap.x,0,box.min.z*.49f);
        const auto tip = car.GetMatrix()*CVector(s.cap.x*.87f,box.max.y*.57f,0.f);
        const auto low = car.GetMatrix()*sill;
        for(int j=1;j<=4;j++) {
            const float t = phase*j*.25f;
            if(t<.08f) continue;
            const auto p = cap*(1-t)*(1-t) + low*(2*t*(1-t)) + tip*t*t;
            Flame(car,p,.18f+.13f*t);
        }
        CPointLights::AddLight(CPointLights::LIGHT_POINT,cap,CVector(0,0,0),
            1.2f+.8f*phase,.89f,.34f,.09f,CPointLights::FOG_NONE,true);
    }
    for(int i=0;i<4;i++) {
        auto& tyre = s.tyres[i];
        if(tyre.flame) {
            auto* col = car.GetColModel();
            if(col->lines && i<col->numLines)
                Flame(car,car.GetMatrix()*(col->lines[i].p1+CVector(0,0,.32f)),.44f);
        }
        if(car.GetStatus()==STATUS_SIMPLE || car.m_aWheelTimer[i]<=0.f) continue;
        const auto& contact = car.m_aWheelColPoints[i];
        const auto p = contact.point;
        const auto surface = contact.surfaceB;
        if(surface==SURFACE_WATER) continue;
        const bool slip = car.m_aWheelState[i]==WHEEL_STATE_SPINNING || car.m_aWheelState[i]==WHEEL_STATE_SKIDDING;
        const auto trail = car.m_vecMoveSpeed*(-.09f)+CVector(0,0,.04f);
        const bool sand = surface==SURFACE_SAND;
        const bool dirt = surface==SURFACE_GRASS || surface==SURFACE_MUD_DRY || surface==SURFACE_GRAVEL;
        if((sand || dirt) && (speed>.1f || slip)) {
            const float level = sand ? cfg.sand : cfg.dirt;
            RwRGBA colour = sand ? RwRGBA{205,176,112,210} : RwRGBA{104,78,49,200};
            if(level) CParticle::AddParticle(PARTICLE_WHEEL_DIRT,p,trail,nil,level*.18f,colour);
        } else if(slip && cfg.rubber) {
            CParticle::AddParticle(PARTICLE_RUBBER_SMOKE,p,trail,nil,.39f*cfg.rubber*(1.f+s.spin));
        }
    }
}
