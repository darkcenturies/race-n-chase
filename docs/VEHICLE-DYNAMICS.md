# Vehicle Dynamics

Enable **Vehicle Dynamics** in **Options → Mod Loader → Modifications**. It starts off. Quit normally to save the selection. Edit [VehicleDynamics.ini](../mods/open_beta/modloader/Vehicle%20Dynamics/VehicleDynamics.ini) and restart to change individual effects or override a model by its IDE name. Use `off` to leave a car on its original behavior.

- **EngineCrank** delays power when the player enters a car with its engine off. A healthy sports car takes 675–975 ms, an ordinary sedan 825–1,245 ms and a vehicle of mass 3,000 or more 1,650–2,730 ms. Damage can extend the wait to 3,800 ms.
- **ProgressiveLaunch** eases forward throttle at low speed. The initial fraction depends on the class. Brake and handbrake input bypass this ramp.
- **EngineStalls** can stop a badly damaged car on a severe impact. Release and press the accelerator to restart. Holding it down never repeats a failed start. At 250–349 health the first attempt turns over without catching. Below 250, the engine cuts out and another press clicks until repair. These thresholds are Race’n’Chase tuning.
- **BreakableGlass** traces shot paths against the visible vehicle. On a stock Kuruma, one frontal hit cracks the windshield and another breaks it. Fragments come from the windshield geometry even when the collision model has no glass triangles. Side and rear panes can break independently. Repair restores the windows. Custom cars need recognizable window materials and separate meshes for independent panes.

## Driving

The starter relay, motor and compression pulses follow the actual start timer. Pitch changes with class and damage. Ignition, cutout and a failed start have separate cues. Leaving during a start stops the crank and leaves the engine off. CrashSounds adds a brief body impact to the normal material sounds, with a 250 ms cooldown unless the next hit is stronger. The player generates the effects as mono samples for the game’s spatial audio mixer. It uses no San Andreas sound files.

Hold the accelerator during entry to leave the driver's door open. Coast for a second while moving to start pulling it shut. An open door lights the cabin. If both front exits are blocked, the driver can break the windshield and climb onto the bonnet. The car must be upright and have a windshield node and a clear landing surface. Buses retain the original exit.

Hold brake and throttle together from rest with the handbrake released. Both fronts spin on front-wheel drive, both rears on rear-wheel drive and all four on four-wheel drive. The car’s loaded handling data selects the driven wheels. OpenDiff limits one side during normal acceleration only. A hard launch in a rear-driven muscle car can lift its nose. In the air, accelerate to lift the nose or brake to lower it.

Revs, shifts and speed shake the body. Suspension response depends on class. Heavy impacts can jolt the driver and damage individual springs. SUVs are exempt from broken springs. Crash volume follows relative speed. Light fences, signs and boxes give way more easily. Frontal hits can carry pedestrians over the bonnet. Extra collision volumes follow the hinges of open doors, bonnets and boots.

## Damage and fire

After a puncture, the tyre loses pressure over 1.35 seconds. The lower sidewall spreads at the road, the rolling radius decreases and grip falls gradually. Only a nearly flat tyre moving over a hard surface sends up small bursts of sparks. Set **Levels → Sparks** to **off** to suppress these bursts. A pop and air release give way to a speed-dependent flap. The rim scrape requires hard ground. The two rear axles of a tandem share one damage slot per side and split the spark bursts. Repair restores the wheel. Custom wheels need editable geometry and the standard wheel scale for the contact patch to line up.

A high-speed puncture can cause a spin or rollover. Driving continuously on a burst tyre for 30 seconds can start a fire. An inverted car with a hot engine can catch fire.

A shot near the fuel filler starts a fire that spreads toward the engine. The model's bounds define a filler zone on either rear quarter and a front engine zone. These are estimates for GTA III cars. Regional damage defaults to 70% on bodywork and 130% at the engine.

## Tuning

Under **Classes**, numeric IDE IDs take priority over model names. Unlisted cars use their handling data. **Levels** accepts off, low, medium and high for suspension, speed shake, tyre and engine smoke, sand, dirt and sparks.

Set individual **On/Off** switches to 0 to disable the added behavior. OpenDiff and MuscleWheelie depend on Wheelspin. ShotTyresFlip and BurstTyresCatchFire depend on TyreBursts. Breaking intact glass during an escape needs BreakableGlass.

**Handling** gates launch, spin, airborne control, suspension changes, puncture rollovers and impact physics. **DriverJolt** is independent. **SAMP** provides a local player-only compatibility preset that suppresses handling and damage changes. Race'n'Chase has no SA-MP integration. The older **Effects** switches remain readable, including CrashStalls as a fallback for EngineStalls.

This is a native adaptation of the car features in [Izzy’s Lively Vehicle Physics 2.0 for San Andreas](https://www.nexusmods.com/gtasanandreas/mods/3195). The starter uses the observed timing curve. Class mapping, forces, impact thresholds, contact volumes and the climb animation are specific to Race'n'Chase and its [re3](https://github.com/Hezkore/re3) and [GTA Extended](https://github.com/x87/gta-extended-2025) integration. Motorcycle features are excluded. The mod contains no SA plugin or assets.
