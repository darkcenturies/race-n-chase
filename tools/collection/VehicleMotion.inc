// Runs in the automobile translation unit. Frame impulses use re3's 50 Hz
// units. Durations use simulation milliseconds, independent of render FPS.
static float SecondsMs() { return CTimer::GetTimeStep() * 20.f; }
static bool PlayerCar(CVehicle& car)
{
    return car.GetStatus() == STATUS_PLAYER && car.pDriver && car.pDriver == FindPlayerPed();
}
static CVehicle* Automobile(CEntity* entity)
{
    if(!CollectionFeatures::VehicleDynamicsEnabled() || !entity || !entity->IsVehicle()) return nullptr;
    auto* car = static_cast<CVehicle*>(entity);
    return Active(*car) ? car : nullptr;
}

bool DemoTyres()
{
    return CollectionFeatures::VehicleDynamicsEnabled() && Config().flat;
}
CVector HitPoint(CEntity* entity,const CVector& point)
{
    return Automobile(entity) ? point : CVector(0,0,0);
}

static void Pedals(CAutomobile& car)
{
    if(!Active(car) || !PlayerCar(car)) return;
    auto& s = Track(car);
    s.burnout = false;
    if(!Config().spin || !car.bEngineOn || car.bIsHandbrakeOn || s.stalled || s.starter.duration) return;
    const auto pad = CPad::GetPad(0);
    const float gas = pad->GetAccelerate()/255.f, brake = pad->GetBrake()/255.f;
    if(gas > .6f && brake > .55f && Abs(DotProduct(car.GetForward(),car.m_vecMoveSpeed)) < .12f) {
        s.burnout = true;
        car.m_fGasPedal = gas;
        car.m_fBrakePedal = brake;
    }
}

static void Motion(CAutomobile& car)
{
    if(!Active(car)) return;
    auto& s = Track(car);
    const auto& cfg = Config();
    const float dt = CTimer::GetTimeStep();
    const float speed = Abs(DotProduct(car.m_vecMoveSpeed,car.GetForward()));
    const auto tune = Dynamics(s.type);
    const bool player = PlayerCar(car);
    const float throttle = Max(0.f, car.m_fGasPedal);
    const float demand = throttle / s.tune.launch;
    const bool burning = s.burnout && player;
    const bool grounded = car.m_nWheelsOnGround > 0;
    const float rpm = (CTimer::GetTimeInMilliseconds() + (car.m_randomSeed & 255)) * .042f;
    if(!grounded && player && cfg.air && !car.bIsInWater && car.GetStatus()!=STATUS_WRECKED) {
        auto pad = CPad::GetPad(0);
        const float amount = Pitch(pad->GetAccelerate()/255.f,pad->GetBrake()/255.f,
                                   DotProduct(car.m_vecTurnSpeed,car.GetRight()));
        car.ApplyTurnForce(car.GetUp() * (.00165f * amount * car.m_fTurnMass * dt),car.GetForward());
    }
    if(s.gear >= 0 && s.gear != car.m_nCurrentGear) s.shift = throttle;
    s.gear = car.m_nCurrentGear;
    if(grounded && car.bEngineOn && car.GetUp().z > .3f) {
        const float wave = Sin(rpm) + .4f * Sin(1.7f*rpm);
        const float torque = 2.f*(throttle-s.lastGas) + .22f*s.shift + .017f*throttle*wave*dt;
        const float shake = cfg.speed * Unit((speed-.5f)/.65f);
        const float roll = (cfg.shake ? tune.roll * torque * .0024f : 0.f) + .00067f*shake*wave*dt;
        car.ApplyTurnForce(car.GetUp() * (car.m_fTurnMass*roll),car.GetRight());
        car.ApplyTurnForce(car.GetUp() * (car.m_fTurnMass*dt*
            (.00055f*shake*Cos(rpm*.73f) - (cfg.shake ? .00065f*s.shift : 0.f))),car.GetForward());
    }
    s.lastGas = throttle;
    s.shift *= Max(0.f,1.f-dt*.17f);
    if(!player || !cfg.spin || !car.bEngineOn || car.bIsHandbrakeOn || !grounded || s.stalled) {
        s.spin = 0;
        return;
    }
    if(demand < .38f || speed > .32f) s.lifted = false;
    const float slip = burning ? 1.f : Unit((demand-.76f)*5.f) * Unit(1.f-speed/.165f);
    if(slip > 0.f && !s.spin) {
        const int axle = car.pHandling->Transmission.nDriveType == 'F' ? 0 : 1;
        // Less spring compression indicates the more lightly loaded side.
        s.slippingSide = car.m_aSuspensionSpringRatio[axle] >= car.m_aSuspensionSpringRatio[axle+2] ? 0 : 2;
    }
    s.spin = slip * tune.spin;
    if(burning && car.pHandling->Transmission.nDriveType=='4' && car.m_nWheelsOnGround>=2) {
        // With all four wheels slipping there is no braked axle left to
        // hold a gentle slope. Keep a bounded longitudinal brake force.
        const float limit = .003f*dt;
        const float hold = Clamp(DotProduct(car.GetForward(),car.m_vecMoveSpeed),-limit,limit);
        car.ApplyMoveForce(car.GetForward()*(-hold*car.m_fMass));
    }
    if(burning && car.pHandling->Transmission.nDriveType=='R') {
        car.ApplyTurnForce(car.GetRight()*(car.m_fTurnMass*.0022f*car.m_fSteerAngle*dt),
                           -1.f*car.GetForward());
    }
    if(cfg.wheelie && s.type == Muscle && !s.lifted && !burning && slip > .7f &&
       car.GetUp().z > .91f && car.m_nWheelsOnGround >= 3 && car.pHandling->Transmission.nDriveType != 'F') {
        car.ApplyTurnForce(car.GetUp()*(.049f*car.m_fTurnMass),car.GetForward());
        car.ApplyMoveForce(car.GetUp()*(.027f*car.m_fMass));
        s.lifted = true;
    }
}

void Wheel(CVehicle& car, int i, float& thrust, float& brake, float& grip, uint16_t& status)
{
    if(i < 0 || i > 3 || !Active(car)) return;
    auto& s = Track(car);
    if(status == WHEEL_STATUS_BURST && Config().flat) {
        status = WHEEL_STATUS_OK; // Suppress random lateral kicks on the flat.
        grip *= s.tyres[i].grip();
    }
    if(s.broken[i]) grip *= .66f;
    if(!s.spin || !PlayerCar(car) || !Driven(car.pHandling->Transmission.nDriveType,i)) return;
    // An axle released by the standalone Burnouts provider already has
    // zero adhesion. Limiting torque to its grip would zero one wheel.
    if(grip<=0.f) return;
    bool single = !s.burnout && Config().diff && Dynamics(s.type).open;
    if(single && (i & 2) != s.slippingSide) {
        // Torque on the loaded wheel is limited by the slipping wheel.
        thrust = Min(thrust,.18f*grip*CTimer::GetTimeStep());
        return;
    }
    if(s.burnout) {
        brake = 0;
        grip *= .04f;
        thrust = Max(thrust,.001f);
    } else {
        grip *= 1.f-.86f*s.spin;
        thrust *= 1.f+1.55f*s.spin;
    }
}

static float Spring(CAutomobile& car,int i,float stock)
{
    if(!Active(car)) return stock;
    auto& s = Track(car);
    return stock*Pressure(Dynamics(s.type).softness,s.broken[i],Config().soft);
}
static bool Deflated(CAutomobile& car)
{
    return Active(car) && Config().flat;
}
static float RollingRadius(CAutomobile& car,int i,float radius)
{
    return Deflated(car) ? radius*(1.f-Track(car).tyres[i].radiusLoss()) : radius;
}

// The LOD callback selects a shared wheel after the automobile poses it.
// Scope the active car to this draw, including nested vehicle renders.
static thread_local CAutomobile* renderingCar = nullptr;
struct WheelDraw {
    CAutomobile* previous = renderingCar;
    explicit WheelDraw(CAutomobile& car)
    {
        renderingCar = Deflated(car) ? &car : nullptr;
    }
    ~WheelDraw() { renderingCar = previous; }
};

RpGeometry* WheelGeometry(RpAtomic* atomic, RpGeometry* original)
{
    if(!renderingCar || !Eligible(original)) return original;
    auto& car = *renderingCar;
    auto* frame = RpAtomicGetFrame(atomic);
    const int nodes[] = {CAR_WHEEL_LF,CAR_WHEEL_LB,CAR_WHEEL_RF,CAR_WHEEL_RB,CAR_WHEEL_LM,CAR_WHEEL_RM};
    int slot = 0;
    while(slot < 6 && car.m_aCarNodes[nodes[slot]] != frame) ++slot;
    if(slot == 6) return original;
    const int i = slot < 4 ? slot : (slot == 4 ? CARWHEEL_REAR_LEFT : CARWHEEL_REAR_RIGHT);
    auto& state = Track(car);
    const auto& tyre = state.tyres[i];
    if(!tyre.flat || car.m_aWheelTimer[i] <= 0.f ||
       car.Damage.GetWheelStatus(i) != WHEEL_STATUS_BURST) return original;
    auto& buffer = state.wheels[slot];
    if(buffer.source != original) {
        buffer.clear();
        buffer.copy = Re3CopyVehicleGeometry(original);
        if(!buffer.copy) return original;
        original->addRef();
        buffer.source = original;
    }
    // Project the road normal into the rotating wheel. Rebuild from
    // pristine vertices so the flat spot stays at the contact patch.
    const CMatrix basis(RwFrameGetMatrix(frame));
    CVector normal(0,0,1);
    if(car.m_aSuspensionSpringRatioPrev[i] < 1.f) {
        const auto& n = car.m_aWheelColPoints[i].normal;
        if(DotProduct(n,car.GetUp()) > .75f)
            normal = CVector(DotProduct(n,car.GetRight()),DotProduct(n,car.GetForward()),DotProduct(n,car.GetUp()));
    }
    CVector up(0,DotProduct(normal,basis.GetForward()),DotProduct(normal,basis.GetUp()));
    up.Normalise();
    const auto* src = original->morphTargets[0].vertices;
    auto* dst = buffer.copy->morphTargets[0].vertices;
    buffer.copy->lock(rw::Geometry::LOCKVERTICES);
    for(int j=0;j<original->numVertices;++j) {
        const float lift = tyre.compression(-(src[j].y*up.y + src[j].z*up.z),
                                            src[j].y*src[j].y+src[j].z*src[j].z);
        dst[j] = src[j];
        dst[j].y += lift*up.y;
        dst[j].z += lift*up.z;
        dst[j].x += lift*.30f*Clamp(src[j].x*6.f,-1.f,1.f);
    }
    buffer.copy->unlock();
    return buffer.copy;
}
static bool Burst(CAutomobile& car,int i)
{
    if(!Deflated(car)) return false;
    auto& s = Track(car);
    s.tyres[i] = {};
    const float speed = Abs(DotProduct(car.GetForward(),car.m_vecMoveSpeed));
    if(Config().flip && speed > .46f && car.GetUp().z > .35f) {
        const float force = Unit((speed-.46f)/.47f);
        const float side = i < 2 ? -1.f : 1.f;
        car.ApplyTurnForce(car.GetRight()*(side*force*.06f*car.m_fTurnMass),
                           car.GetForward()*((i & 1) ? -1.f : 1.f));
        if(Draw() < .32f*force)
            car.ApplyTurnForce(car.GetUp()*(.115f*force*car.m_fTurnMass),car.GetRight()*side);
    }
    return true;
}

static bool CanIgnite(CAutomobile& car)
{
    return car.bCanBeDamaged && !car.bFireProof && !car.bExplosionProof && !car.bIsInWater &&
        car.GetStatus() != STATUS_WRECKED && car.m_fHealth > 0;
}
static CVector Cap(CVehicle& car,float side)
{
    const auto& box = car.GetColModel()->boundingBox;
    return CVector(side * box.max.x, box.min.y*.66f, box.min.z + .56f*(box.max.z-box.min.z));
}
void Hit(CVehicle& car,const CVector& point,float& damage,bool bullet)
{
    if(!Active(car) || !bullet || point.MagnitudeSqr() == 0.f) return;
    const auto& box = car.GetColModel()->boundingBox;
    const CVector local = Invert(car.GetMatrix()) * point;
    const float side = local.x < 0 ? -1.f : 1.f;
    const auto& cfg = Config();
    if(cfg.fuel && (local-Cap(car,side)).MagnitudeSqr() < .27f*.27f && CanIgnite(static_cast<CAutomobile&>(car))) {
        auto& s = Track(car);
        if(!s.fuel) {
            s.fuel = 1.f;
            s.cap = local;
            if(car.GetStatus() == STATUS_SIMPLE) {
                car.SetStatus(STATUS_PHYSICS);
                CCarCtrl::SwitchVehicleToRealPhysics(&car);
            }
        }
    }
    damage *= DamageScale(local.y > box.max.y*.44f,cfg.engine,cfg.body);
}
static float Region(CAutomobile& car,int piece)
{
    if(!Active(car)) return 1.f;
    return DamageScale(piece == CAR_PIECE_BONNET || piece == CAR_PIECE_BUMP_FRONT ||
        piece == CAR_PIECE_WING_LF || piece == CAR_PIECE_WING_RF, Config().engine, Config().body);
}
static void Crash(CAutomobile& car, State& s, int piece, float impulse)
{
    if(Config().driver && PlayerCar(car)) s.kick = Unit(impulse/(car.m_fMass*.42f));
    if(!Config().spring || s.type == SUV || car.bCollisionProof || car.bIsInWater ||
       !Severe(impulse,car.m_fMass,.3f)) return;
    const auto now = CTimer::GetTimeInMilliseconds();
    if(s.lastImpact && uint32(now-s.lastImpact) < 550) return;
    s.lastImpact = now;
    if(Draw() > Unit(impulse/car.m_fMass - .15f)) return;
    int i = 0;
    switch(piece) {
    case CAR_PIECE_DOOR_RF: case CAR_PIECE_WHEEL_RF: case CAR_PIECE_WING_RF: i=2; break;
    case CAR_PIECE_DOOR_LR: case CAR_PIECE_WHEEL_LR: case CAR_PIECE_WING_LR: i=1; break;
    case CAR_PIECE_DOOR_RR: case CAR_PIECE_WHEEL_RR: case CAR_PIECE_WING_RR: i=3; break;
    case CAR_PIECE_DOOR_LF: case CAR_PIECE_WHEEL_LF: case CAR_PIECE_WING_LF: break;
    default:
        for(int j=1;j<4;j++) if(car.m_aSuspensionSpringRatio[j]<car.m_aSuspensionSpringRatio[i]) i=j;
        if(piece==CAR_PIECE_BUMP_REAR || piece==CAR_PIECE_BOOT) i |= 1;
        if(piece==CAR_PIECE_BUMP_FRONT || piece==CAR_PIECE_BONNET) i &= 2;
    }
    s.broken[i] = true;
}
void Jolt(CVehicle* car,CPed* ped,CVector& seat)
{
    if(car && car->pDriver == ped && Active(*car)) {
        const float k = Track(*car).kick;
        seat.y += .18f*k;
        seat.z -= .07f*k;
    }
}
float Sound(CEntity* first,CEntity* second,float power)
{
    auto* a = Automobile(first);
    auto* b = Automobile(second);
    if((!a && !b) || !Config().sounds) return power;
    const float speed = ((a ? a->m_vecMoveSpeed : CVector(0,0,0)) -
                         (b ? b->m_vecMoveSpeed : CVector(0,0,0))).Magnitude();
    // Keep the two native surface voices. Add one body transient per
    // impact, allowing a harder second hit through the contact debounce.
    auto& s = Track(a ? *a : *b);
    const uint32 now = CTimer::GetTimeInMilliseconds();
    const float level = Unit((speed-.12f)*2.f) * Unit(power/35.f);
    if(level>.06f && (now-s.crashTime>250 || level>s.lastCrash*1.35f)) {
        s.crashTime = now;
        s.impact = s.lastCrash = level;
    }
    return power*CrashGain(speed);
}
bool Breakable(CEntity* entity,CEntity* obstacle)
{
    auto* car = Automobile(entity);
    if(!car || !Config().objects || !obstacle || !obstacle->IsObject() ||
       car->m_vecMoveSpeed.MagnitudeSqr() < .015f) return false;
    auto& obj = *static_cast<CObject*>(obstacle);
    if(obj.bInfiniteMass || obj.ObjectCreatedBy == MISSION_OBJECT || obj.m_fUprootLimit > 1500.f) return false;
    char name[48];
    strncpy_s(name, CModelInfo::GetModelInfo(obj.GetModelIndex())->GetModelName(), _TRUNCATE);
    _strlwr_s(name);
    return strstr(name,"fence") || strstr(name,"sign") || strstr(name,"box") || strstr(name,"crate") ||
           strstr(name,"barrier") || strstr(name,"bollard") || strstr(name,"railng") ||
           strstr(name,"barric") || strstr(name,"roadwork");
}
bool OverHood(CVehicle* car,const CVector& delta)
{
    return car && Active(*car) && Config().hood && DotProduct(car->m_vecMoveSpeed,car->GetForward()) > .13f &&
           DotProduct(delta,car->GetForward()) > .4f*car->GetColModel()->boundingBox.max.y;
}
