bool Starting(CVehicle* car)
{
    auto it = cars.find(car);
    return it != cars.end() && it->second.starter.duration;
}

bool FlatAudio(CVehicle* car)
{
    return DemoTyres() && Active(*car);
}

Mix Audio(CVehicle* vehicle)
{
    Mix mix;
    auto it = cars.find(vehicle);
    if(it == cars.end() || !Active(*vehicle) || vehicle->GetStatus()==STATUS_WRECKED) return mix;
    auto& car = *static_cast<CAutomobile*>(vehicle);
    auto& s = it->second;
    const auto now = CTimer::GetTimeInMilliseconds();
    if(PlayerCar(car) && car.pDriver->GetPedState()!=PED_EXIT_CAR &&
       car.pDriver->GetPedState()!=PED_DRAG_FROM_CAR) {
        if(now-s.cueTime<200) mix.cue = s.cue;
        mix.pitch = (car.m_fMass>=3000.f ? .78f : s.type==Sports || s.type==Super ? 1.12f : 1.f)
            + .004f*float(car.m_randomSeed & 15);
        const auto elapsed = now-s.starter.began;
        if(elapsed>80 && s.starter.running(now)) {
            const float wear = Unit((800.f-car.m_fHealth)/550.f);
            const float wind = Unit((elapsed-80)/190.f);
            const float fade = Unit((s.starter.duration-elapsed)/85.f);
            mix.load = wear;
            mix.starter = wind*fade;
            mix.pitch *= (.68f+.32f*wind)*(1.f-.19f*wear+.045f*Sin(elapsed*.038f));
        }
    }
    s.cue = -1;
    if(now-s.crashTime<140) mix.impact = Sqrt(s.impact);
    s.impact = 0;
    if(!Config().flat || car.bIsInWater || car.GetStatus()==STATUS_SIMPLE) return mix;
    for(int i=0;i<4;i++) {
        const auto& tyre = s.tyres[i];
        if(!tyre.flat || car.Damage.GetWheelStatus(i)!=WHEEL_STATUS_BURST ||
           car.m_aWheelTimer[i]<=0.f || car.m_aSuspensionSpringRatioPrev[i]>=1.f) continue;
        const auto& hit = car.m_aWheelColPoints[i];
        const auto velocity = car.GetSpeed(hit.point-car.GetPosition());
        const float speed = (velocity-hit.normal*DotProduct(velocity,hit.normal)).Magnitude();
        const float amount = tyre.collapse()*Unit((speed-.018f)/.22f);
        if(amount>mix.roll) {
            mix.roll = amount;
            const float radius = car.m_aSuspensionLineLength[i]-car.m_aSuspensionSpringLength[i];
            // Five flaps per second in the loop. One flap per revolution.
            mix.rate = Clamp(speed*50.f/Max(1.f,31.416f*radius*(1.f-tyre.radiusLoss())),.42f,2.4f);
        }
        if(Scrapes(hit.surfaceB) && hit.normal.z>.45f)
            mix.metal = Max(mix.metal,Unit((tyre.flat-.92f)/.08f)*Unit((speed-.12f)/.37f));
    }
    return mix;
}
