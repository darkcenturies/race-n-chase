# Race'n'Chase

**Race'n'Chase** is a Windows x64 modding framework for classic *Grand Theft Auto III*. It combines [Hezkore’s re3][hez] and [x87’s GTA Extended][extended]. Double-click **re3.exe** to play the base game. A fresh install starts with all mods off. To try PixelGFX, turn MSAA off first, then enable PixelGFX under **Options → Mod Loader → Modifications**.

The first phase of our rollout pairs Race'n'Chase with the **Open Beta** modpack. We plan to follow it with **Open Alpha** and **expansions for GTA III**, all built on the same framework.

I encourage **re3 modders** to adopt Race'n'Chase as a shared base for new mods and ports.

## Open Beta modpack

Open Beta recreates earlier versions of Liberty City from footage, screenshots and community work. Our map builds on [Alex Moreau’s GTA 3 E3 2001 Edition 2.0][alex] and incorporates Portland scenery and pedestrians from [GTA3D’s *Back to the Streets*][gta3d]. Our own additions include maps, characters, scripts and interpretations of unfinished ideas.

## Mods, presets and saves

A **mod** changes something in the game. A **preset** is a named list of mods and their priorities. For example, you can try a different sky with a preset called **City Lights** and keep your usual setup unchanged. **All custom presets share the base game's save slots.**

- Double-click **re3.exe** to use your usual mods. After the first launch, `[Mods]` in `race-n-chase.ini` beside the executable holds that list.
- Open **GTA III Beta** for Story or **GTA III Beta Demo** for the E3 demo. These shortcuts share their own mod choices. Each has separate saves.
- To change mods in the game, go to **Options → Mod Loader → Modifications**. In the demo, press **Shift+Esc** for the full menu. Quit normally to save your choices. Restart for changes marked pending.

### Make or install a mod

Close the game before editing any files. Work in the folder containing `re3.exe`. Leave your original GTA III installation and `modloader\.data` alone.

1. Create `modloader\My Sunset\data\`. Copy `data\timecyc.dat` from your own GTA III installation into it. For a downloaded loose file mod, put its folder directly under `modloader` and keep its internal paths intact.
2. Edit the copy at `modloader\My Sunset\data\timecyc.dat` in a text editor. Try changing the sky colour for one hour and weather type. Keep the same number of columns. A loose file replacement needs no compiler.
3. Enable **My Sunset** in **Modifications**, quit normally and reopen the same setup. Disable competing sky mods for this test. Compare the same place, hour and weather with the mod on and off.

**Change or disable a mod** in Modifications. Higher priority wins when two mods replace the same file. To edit the mod itself, close the game and change the files in its folder. Every list using that folder will see the change.

**Uninstall a mod you added** by closing the game and moving its folder out of `modloader`. This removes it from every setup. Entries for missing folders are remembered, so putting the folder back can turn it on again. Remove its lines from the lists where you no longer want it. Disable bundled mods in the menu and leave their files in place.

### Create, switch or remove a preset

1. Close the game. Open `race-n-chase.ini` in Notepad and add this section at the end. Use the exact name of your mod folder.

   ```ini
   [Preset.City Lights]
   My Sunset=70
   ```

2. Save the file. In File Explorer, open the folder containing `re3.exe`, type `cmd` in the address bar and press Enter. Run `re3.exe --preset "City Lights"`. For a shortcut, create one for `re3.exe` and append a space and `--preset "City Lights"` after the closing quote in **Properties → Target**.
3. Edit the list in **Modifications** and quit normally. Only the list you opened changes. Double-click **re3.exe** any time to return to your usual list. There is no preset to reset.

Each preset is a complete list. An empty section starts with all mods off. To start from your usual setup, copy the lines under `[Mods]` into the new section, stopping before the next heading.

- **Change priority** by setting a value from 1 to 100. Use `My Sunset=0` to disable it. The menu may write `off,70` to remember the previous priority.
- **Remove a mod from one preset** by deleting its line in that section only. The folder and other presets stay intact.
- **Copy or rename a preset** by copying its section or editing its heading. Give it a unique name and update the launch command. Use 1–48 letters A–Z, digits, internal spaces, hyphens or underscores. Classic, Story and Demo are reserved.
- **Delete a preset** by removing its heading and the lines beneath it up to, but excluding, the next heading. Keep `[Mods]` and the other sections. This leaves your mods and saves on disk.

### Find and protect your saves

Open `userfiles` beside `re3.exe`. Pick the folder for the game you launched.

- `userfiles\classic` — base game and **every custom preset**, sharing the same eight slots.
- `userfiles\story` — GTA III Beta.
- `userfiles\demo` — GTA III Beta Demo.

**Before changing missions or the map**, keep your current slot and note which mods you used. If a warning lists mods, **No** closes the launcher so you can change the list. **Yes** starts the game with those mods. Choose **New Game** and save in an **empty slot**. For example, keep your usual game in slot 1 and use slot 2 for the new missions. Reopen the matching mod list before loading each save. The warning cannot detect every incompatibility.

**Back up or restore** with the game closed. Copy the whole mode folder somewhere safe and keep a copy of `race-n-chase.ini` with it. Slot 1 is `GTA3sf1.b`. If present, keep `GTA3sf1.b.darkel` with it for Darkel progress. To restore a slot, copy its files back into the same mode folder after preserving any newer progress. To free a slot, move its files out of that folder. Avoid mixing slots between modes.

See [preset syntax and upgrades](docs/BUILDING.md#mod-presets) and the [source build guide](docs/BUILDING.md) for engine changes.

## Changes from retail GTA III

The **Engine** rows cover Race'n'Chase. The remaining rows cover **Open Beta**, with **53 switches** in the standalone build. These include the [original 35 switches and their 128 components and variants](docs/COMPONENTS.md) and [18 additional mods](standalone/additions.json).

**†** marks further changes in the [Collection source][collection] outside this standalone build. Restart the game when the menu marks a change as pending.

| Category | Feature | What changes |
| --- | --- | --- |
| Engine | **Rendering and audio** | Race'n'Chase uses [librw][rw], [Hezkore’s Direct3D 9 backend](https://github.com/Hezkore/librw) and [OpenAL Soft](https://github.com/kcat/openal-soft). Game logic runs at 30 Hz independently of rendering. Moving headlights keep their glare aligned between frames, and motion blur follows frame timing. |
| Engine | **Graphics options** | Native-resolution widescreen, windowed and borderless modes, frame limits, VSync, anti-aliasing, trails, PS2-style transparency, colour filters and vehicle rendering options. Pedestrian and traffic density can be adjusted separately. |
| Engine | **Camera and controls** | First-person view, adjustable field of view, photo mode and gallery, key rebinding, automatic controller prompts, stick dead zones, vibration and separate aiming and look sensitivities. |
| Engine | **Driving** | GPS routing, radar zoom, radio icons, burst tyres, breakable windscreens, melee damage to vehicles and the option to shut off the engine by holding the exit button. |
| Engine | **Window focus** | Switching apps releases the mouse and mutes game audio until you return. The renderer restores vehicle lighting after a display reset. |
| Engine | **Classic game defaults** | Health regenerates up to 50 after a pause in damage when standing still or in a vehicle. Distant lights are on. Set HealthRegenerationUpToHalf or EnableDistantLights to 0 in `race-n-chase.ini` beside `re3.exe` to turn either off. Open Beta keeps its own settings. |
| Engine | **Mod Loader** | [LINK/2012’s Mod Loader][ml] and [Cowboy-69’s re3 port][loader] let you add loose folders, set priorities and switch mods under **Options → Mod Loader → Modifications**. Priority defaults to **50**. Higher numbers win file conflicts, and **0** disables the mod. Ties go to the last folder alphabetically. Restart after changing priorities. Grouped switches remember which parts you selected. |
| Engine | **Live changes** | Models, textures, collision, handling, weather, audio and compatible scripts can refresh during play. Active scripts and loaded objects may keep the previous version until they reload. The engine reads relocated models from their actual archive positions. |
| Engine | **Profiles** | The framework keeps original game files intact, caches prepared assets and separates saves. **Race'n'Chase** starts with an empty mod list. Open Beta uses a shared mod selection in the current source. |
| Engine | **FusionFix** | Our adaptation of [ThirteenAG’s GTA III FusionFix][fusion] addresses timing, water rendering, visibility at steep camera angles, widescreen framing, display modes and input stalls with high-polling-rate mice. Options include subtitle size, menu frame rate, menu blur and a radio station lock.<br><sub>FusionFix for re3</sub> |
| Combat | **Police Door Cover** | At two or more wanted stars, officers leaving a stopped patrol car can hold the open front doors for up to 3.4 seconds while facing an armed player. The doors keep their normal collision. |
| Combat | **Blood Splatter** | Larger, faster blood sprays and more frequent, wider marks on the ground. |
| Combat | **Detached Heads** | Eligible pedestrian heads can tumble and roll after a headshot or explosion. Shooting a detached head moves it again and produces a short blood spurt and impact sound. Blood Splatter controls the spray independently. |
| Combat | **Explosion Lighting** | Blasts cast a warm flash on nearby surfaces that fades over roughly 0.7 seconds. The surface effect uses depth textures with MSAA off. |
| Combat | **Weapon Recoil** | The shoulder, elbow and wrist kick up after a pistol shot and settle back. The camera and aim stay steady. |
| Combat | **Alpha Colt and Uzi** | Early Colt .45 and Uzi models and a new Uzi texture, with the original weapon stats and collision. |
| Combat | **Manual Reload** | Press **R** to reload a supported weapon before the magazine is empty. |
| Combat | **Shoulder aiming** | The AK and shotgun regain the over-the-shoulder view, reticle and camera zoom when aiming on foot. |
| Movement | **Player Walk** | Hold **Left Alt** to walk, including diagonally or while holding sprint. Claude uses the Gang 1 unarmed walk. |
| Movement | **Character Animations** | Gang members use Claude’s sprint animation at their own running pace. The sideways hand pose also applies to NPCs holding one-handed weapons.<br><sub>GTA III Gang Sprint · Sideways Hand Animation</sub> |
| Missions | **Save compatibility** | The engine fixes false corruption warnings on valid base game saves and checks save records before loading. Darkel progress stays in a separate file beside the save. |
| Missions | **Story Mission Revisions** | Places a Sentinel in the opening getaway, adjusts script heights around Liberty Campus and adds Donald Love’s silent butler to the rooftop scene.<br><sub>Beta Story Cars · Campus Story Heights · Donald Love's Butler</sub> |
| Missions | **Luigi’s missions** | The docks encounter uses a pink Perennial, revised character positions and a camera that switches to a higher angle if you block the shot. *Drive Misty for Me* gives you 90 seconds to reach Joey’s. *The Fuzz Ball* lets all eight passengers board one bus or coach. *Luigi’s Girls* supports either pickup order.<br><sub>Luigi's Girls</sub> |
| Missions | **Marty Chonks** | After *Drive Misty for Me*, a pager message and phone icon lead to the four Trenton jobs. The phone is available from 09:00 to 18:59.<br><sub>Marty Chonks Payphone</sub> |
| Missions | **Darkel Missions** | Two reconstructed jobs start at the tunnel with voiced briefings, close-ups and cane taps. *I Scream, You Scream* uses the ice-cream van sequence in place of the overlapping El Burro job. *Bad Business* gives you a rocket launcher and one minute to hit 20 targets. The first job unlocks the Magnum with 18 rounds and the second unlocks the Minigun with 200 rounds. Pager messages point you to refill pickups at the tunnel. |
| Missions | **Beta Paramedic** | *Crazy Ambulance* has 15 levels. Leaving hospital radio range pauses the clock and hides patient markers. Levels 5 and 10 unlock health and adrenaline at your hideouts and let you restart at 6 and 11. Level 15 unlocks unlimited sprint. |
| Missions | **Scene Skip** | Speeds through eligible conversations and scripted camera sequences. |
| Missions | **Beta Credits** | Restores the cutscene borders and end-credit lettering, extends Maria’s closing speech and keeps the music playing beneath it. |
| Missions | **Trainer** | **Alt+Z** opens the trainer. Change the hotkey, spawn vehicles or jump to locations including Bedford Avenue and Darkel’s tunnel. |
| Vehicles | **Esperanto hydraulics** | Tap **Horn** to raise or lower the front axle. Use the right stick or secondary vehicle axes to adjust the two front corners. The rear suspension responds to weight transfer. Leaving the car resets the suspension. |
| Vehicles | **E3 Space Paint** | The Space in the **Blista** slot uses the Blista’s eight paint combinations. The main body and lower panels take separate colours instead of fixed purple and grey. |
| Vehicles | **Manana Horn** | The regular Manana uses the mission car’s horn sample and pitch. |
| Vehicles | **Yakuza Stinger Trim** | Intact bonnet and boot badges match the damaged panels. Door handles use the secondary paint while mirrors stay separate. |
| Vehicles | **Liberty City Plates** | Early LC plates appear on compatible vehicles, including the Banshee and Kuruma, with support for damaged panels. |
| Vehicles | **Headlight Lens Flares** | Working headlights produce lens reflections as a car approaches head-on. They fade with distance and angle and disappear behind obstructions. Road lighting stays independent. |
| Vehicles | **Beta Vehicle Handling** | Changes driving characteristics independently of the vehicle models and paint. |
| Vehicles | **Vehicle Finish** | Flat body paint, dark glass, the archived GTA3D reflection texture and optional vehicle lighting. The Esperanto has glossier paint, the Stretch has a navy finish, and aircraft use matte surfaces. Interiors draw before the glass.<br><sub>Beta Vehicle Lighting · Dark Vehicle Glass · E3 Flat Vehicle Paint · GTA3D Car Reflections</sub> |
| Vehicles | **Emergency lighting** | Stronger red and blue police flashes and larger pools of reflected emergency light on the road. |
| Vehicles | **Beta Vehicles** | Replaces vehicle models, paint and accessories. The 24 components are grouped below by vehicle type. |
| Vehicles | **Civilian traffic** | Ariant, Hachura, Space, pickup, Alpha Transit in the Pony slot, olive Humvee with a silver bumper, Securicar, wingless and tall-wing Dyablos, and the Diablo Infernus with flame decals.<br><sub>E3 Alpha Humvee · E3 Alpha Transit · E3 Ariant · E3 Diablo Infernus · E3 Hachura · E3 Pickup · E3 Securicar · E3 Space · E3 Dyablo · Red Tall-wing Dyablo</sub> |
| Vehicles | **Taxis and paint** | Alpha Taxi, Checker Cabbie, larger roof lamps, yellow taxi sign, dark wheels, sport rims, flexible RC antennas, GTA3D traffic colours and RomanianDavid’s BCIA paints, including Manana Beta Pink.<br><sub>E3 Alpha Taxi · E3 Checker Cabbie · E3 Yellow Taxi Sign · GTA3D Car Colors · Dark Wheels · Sport Rims · Long RC Antennas</sub> |
| Vehicles | **Public transport** | The orange school bus seats eight visible passengers who board and leave through the stair door. The Felly Tours coach has its own livery and collision. The newer build uses one paint combination in place of the earlier eight. †<br><sub>E3 Alpha School Bus · E3 Felly Tours Coach</sub> |
| Vehicles | **Emergency and service vehicles** | Patrol car with continuous black trim and raised handles, blue Enforcer, ambulance, early helicopter and fire truck. The fire truck’s entire tank turns horizontally, the barrel tilts vertically and water sprays from the nozzle behind the cab.<br><sub>E3 Alpha Chopper · E3 Ambulance · E3 Blue Enforcer · E3 Fire Truck · E3 Patrol Car</sub> |
| Vehicles | **Other finishes** | Matte Dodo and helicopter panels, a revised RC Bandit shell, and flatter paint on the Flatbed, Barracks OL, Trashmaster and Rhino. |
| City | **City & Roads** | Toggle all 39 map components together. Turning the group back on restores your previous selection. |
| City | **Portland** | Revised Harwood pumps, Saint Mark’s terraces, Hepburn Heights blocks, Red Light District, Luigi’s frontage, cinema, Portland View hospital and shop windows. The hospital has warmer entrance lighting. Ammu-Nation gets its arrow and the Frozen Food Produce sign returns. Trenton keeps the retail building and nearby trees.<br><sub>Frozen Food Produce Sign · Harwood Pumps and Saint Marks Streets · Hepburn Heights and Red Light District · Portland View Hospital and Streets · E3 Ammu Nation Frontage · Portland Final/City · Portland Final/Hepburn · Portland Final/Placement · Portland Final/St Marks · Portland Final/Streets</sub> |
| City | **Chinatown** | Brick corner, green, crossing, stepped terraces, shop canopies and market. Later revisions rebuild the shops under the elevated railway, close the alley, realign fire escapes and restore distant façades. †<br><sub>Chinatown Streets · Chinatown Brick Corner · Chinatown Green · Chinatown Terraces · Portland Final/Chinatown</sub> |
| City | **Portland construction** | Cyan scaffolds, weathered street supports, Liberty Construction lettering on both street-facing sides, and separate backs for the rooftop posters at Luigi’s. † |
| City | **Staunton Island** | Bedford Point roads, divided Bedford Avenue, trees, shops, Liberty Memorial Coliseum, waterfront buildings, the mask statue, Torrington police headquarters and canal. Oicho-Kabu Casino gains a revised exterior, roof garden, lighting and collision. Later revisions reconnect the Bedford shop row and repair the police forecourt and canal edges. †<br><sub>Bedford Avenue E3 · Bedford Avenue Trees · Bedford Point Roads · Beta Liberty Memorial Coliseum · Staunton Waterfront and Buildings · GTA 2000 Mask Statue · Torrington Police Headquarters</sub> |
| City | **Liberty Campus** | Reworked ground levels, courtyard, materials, southern buildings, tower roof, tree placement and distant models.<br><sub>Beta Liberty Campus · Campus Courtyard · Campus Ground · Campus Materials · Campus Roofs · Campus South · Campus Tower Roof</sub> |
| City | **Shoreside Vale and transit** | Airport scenery, open steelwork and exposed sleepers on the elevated railway, taller guardrails, a silver train and early subway artwork.<br><sub>Early Subway Artwork · Shoreside Scenery and Airport · E3 Elevated Railway · E3 Silver Train</sub> |
| City | **Street details** | Early tree textures, city props, mixed district lighting and yellow classified pages on street newspapers.<br><sub>Early City Props · Early Tree Textures · Mixed Lighting · Yellow Street Newspaper · District</sub> |
| City | **Big Ass Bagels** | Replaces the coffee stand with a flat wheeled cart, blue signs, pale panels and a dark cabinet. Both intact and damaged versions use smaller front wheels and larger rear wheels based on the fire truck’s rimless design. The original mission triggers and collision remain. |
| City | **Gold Bullion** | Gives the bars in *Bullion Run* a warmer gold finish with less grey reflection. D-Ice still calls the load platinum and the mission rules stay the same. |
| City | **Donkey Does Dallas** | Restores the reconstructed magazine title on top of the stack while keeping the original edges and surrounding artwork. |
| City | **Canopy Shadows** | Adds tree canopy shading to selected areas. |
| City | **Petrol Advertising** | Replaces advertising artwork in street and subway textures. |
| Characters | **Beta Claude** | The default jacket, Alex Moreau’s model, Beta 1–5, Late Beta, the original Claude and custom skins in Player Setup. The selected look carries through prison outfits and cutscenes.<br><sub>Alex's Beta Claude</sub> |
| Characters | **Beta Cast** | Early Luigi, Maria, Donald Love, the trailer robber, Catalina’s black and TV outfits, 8-Ball’s early face and plain prison clothes, Joey’s regular outfit in his second character slot and optional Alpha Misty.<br><sub>Catalina TV Outfit · Beta Joey · 8-Ball Plain Prison Outfit · Beta Donald Love · Keep Player Outfit · Beta Characters · Catalina Black Outfit</sub> |
| Characters | **Pedestrians** | GTA3D pedestrians, early Mafia, Colombian and Diablo pairs, Zaibatsu in the Triad slots, the patrol officer, firefighter, pre-release FBI agents and the pink jacket, skirt and heels at the docks.<br><sub>Beta Fireman · E3 Patrol Officer · Early Colombians · Early Diablos · Early Mafia · GTA 3D Peds · Pink Jacket and Heels · Pre-release FBI Agents</sub> |
| Characters | **Cartel Summer D** | Supplies alternate models and textures for both Colombian gang members. |
| Interface | **Beta HUD** | Restyled clock, cash, ammo, wanted stars, district names, timers and mission counters. Vehicle names are hidden. Mission Passed appears in green without the cash amount. Mission Failed, Busted and Wasted appear in red with gold shadows. Captions and warnings stay clear of results. |
| Interface | **Basic Fonts** | Changes the cash digits independently of HUD colours.<br><sub>Beta HUD Fonts</sub> |
| Interface | **Interface Artwork** | Adds shaded weapon icons, 11 blue character portraits and a pager with its own shell and LCD lettering.<br><sub>Beta Mission Portraits · Beta Pager · Beta Weapon Icons</sub> |
| Interface | **Radar** | Orange and blue city maps with a grey rim. Red world targets, green radar-only objectives and yellow mission routes.<br><sub>E3 City Radar Map · Gray Radar Rim · Orange Radar Map</sub> |
| Interface | **Blinking Blips** | Flashes objective triangles and squares every 600 ms without black outlines. The newer build uses white mission highlights and restores the player arrow. † |
| Interface | **Pager Help Messages** | Queues full-length tips alongside regular pages. A two-beep Bravo-style alert announces incoming messages. |
| Interface | **Loading Screens and Menus** | Adds blue loading art.<br><sub>Blue Loading Screens</sub> |
| Interface | **Beta Menu Colours** | Off by default in the current preset. Enable it to recolour the main menu, Options, Start Game and controls backgrounds. |
| Audio | **Radio and Dialogue** | Alternate Head Radio and Lips 106 mixes, the PS2 police scanner, Asuka’s original Mafia reference in *Under Surveillance* and Catalina’s longer line in *The Exchange*.<br><sub>PS2 Cutscene Dialogue · Beta Radios Lite · PS2 Police Radio</sub> |
| Audio | **Sound Effects** | Early and teaser-based sound banks, the M16 sample pair for the Uzi, six panel impacts and five heavier crash sounds. The retail carjacking voice stays in place.<br><sub>Beta Sound Effects · Teaser Sound Effects</sub> |
| Audio | **Street Musicians** | Buskers play near the Belleville Park monument without requiring story progress. Interrupted performers can return when the area clears. |
| Graphics | **Beta Timecycle** | Changes the sky, fog and lighting through the day.<br><sub>E3 Weather</sub> |
| Graphics | **World Appearance** | Covers early weather, particles and water. Daylight clouds blend into the sky without grey edges.<br><sub>Beta Particles · Beta Water · Early Weather</sub> |
| Graphics | **E3 Color Filter** | Grades daylight, sunset and night separately. The grade warms midtones and deepens shadows while retaining bright pavement detail. |
| Graphics | **E3 Ambient Occlusion** | Adds depth-based contact shading on supported hardware with MSAA off. |
| Graphics | **E3 Lit Tiles** | Brightens selected surfaces and glass entrances. |
| Graphics | **E3 Light Glows** | Enlarges halos around lights, traffic signals and billboards while softening amber streetlamps. |
| Graphics | **No Light Streaks** | Off by default. Removes light trails independently of glows and reflections. |
| Graphics | **No Camera Shake** | Removes impact and explosion shake and its extra blur while preserving controller rumble, scripted cameras and ordinary motion blur. |

Special thanks to **Norbi (restoredguy)**, **Alex Moreau**, **RomanianDavid**, the **re3** and **GTA3D** teams, and [everyone who contributed](CREDITS.md). [Full credits and notices](docs/credits.txt)

[hez]: https://github.com/Hezkore/hez-gta-re3
[extended]: https://github.com/x87/gta-extended-2025
[rw]: https://github.com/aap/librw
[loader]: https://github.com/Cowboy-69/modloader
[ml]: https://github.com/thelink2012/modloader
[alex]: https://drive.google.com/open?id=1GTOnIkTtBUtMadX7v3SHyKlgHgaAKgjT
[collection]: https://github.com/darkcenturies/race-n-chase-collection/blob/3c7a9792f67939570727e1d81ccf19ae400cb992/tools/collection/README.md
[gta3d]: https://www.moddb.com/mods/grand-theft-auto-3d/downloads/build-1-back-to-the-streets
[fusion]: https://github.com/ThirteenAG/WidescreenFixesPack/tree/35ba25ecf47c81332fdbd2c60e3facf5a7cb2c08/source/GTA3.FusionFix
