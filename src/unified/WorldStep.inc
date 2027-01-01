// Called after physics, before any render-only interpolation.
{
    extern bool RncWorldListening();
    extern void RncWorldStep(unsigned, bool, bool, int, float, float, float, float, float, float);
    if (RncWorldListening()) {
        const auto ms = CTimer::GetTimeInMilliseconds();
        const bool mission = CTheScripts::IsPlayerOnAMission();
        if (FindPlayerPed()) {
            auto* vehicle = FindPlayerVehicle();
            const auto position = FindPlayerCoors();
            const auto velocity = FindPlayerSpeed();
            RncWorldStep(ms, true, mission, vehicle ? int(vehicle->GetModelIndex()) : -1,
                         position.x, position.y, position.z, velocity.x, velocity.y, velocity.z);
        } else {
            RncWorldStep(ms, false, mission, -1, 0, 0, 0, 0, 0, 0);
        }
    }
}
