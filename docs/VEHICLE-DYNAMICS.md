# Vehicle Dynamics

Enable **Vehicle Dynamics** in **Options → Mod Loader → Modifications**. It starts off. Quit normally to save the selection. Edit [VehicleDynamics.ini](../modloader/Vehicle%20Dynamics/VehicleDynamics.ini) and restart to change individual effects or override a model by its IDE name. Use `off` to leave a car on its original behavior.

- **EngineCrank** delays power when the player enters a car with its engine off. A healthy sports car takes 675–975 ms, an ordinary sedan 825–1,245 ms and a vehicle of mass 3,000 or more 1,650–2,730 ms. Damage can extend the wait to 3,800 ms.
- **ProgressiveLaunch** eases forward throttle at low speed. The initial fraction depends on the class. Brake and handbrake input bypass this ramp.
- **CrashStalls** can stop a badly damaged car on a severe impact. Press the accelerator to restart.
- **BreakableGlass** traces shot paths against the visible vehicle. On a stock Kuruma, one frontal hit cracks the windshield and another breaks it. Fragments come from the windshield geometry even when the collision model has no glass triangles. Side and rear panes can break independently. Repair restores the windows. Custom cars need recognizable window materials and separate meshes for independent panes.

[Izzy’s Lively Vehicle Physics for San Andreas](https://www.nexusmods.com/gtasanandreas/mods/3195) inspired this mod. The common starter calculation follows the observed SA timing. Class assignments, launch curves, impact thresholds and glass handling are specific to Race'n'Chase and its [re3](https://github.com/Hezkore/re3) and [GTA Extended](https://github.com/x87/gta-extended-2025) integration. The mod does not include the SA plugin, its full set of effects or any SA assets.
