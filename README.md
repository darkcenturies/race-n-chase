# Race'n'Chase

Race'n'Chase is a modding framework for the classic PC version of *Grand Theft Auto III*. Its first modpack, **Open Beta**, recreates an earlier Liberty City using footage, screenshots and community research.

[Open Beta 1.1](CHANGELOG.md) includes the fixes from the 1.0 revisions and 1.1-RC1, plus the Portland park repairs. You can update from 1.1-RC1 with **Include release candidates** on or off.

## First time installing?

[**Download Open Beta for Windows x64**](https://github.com/darkcenturies/race-n-chase/releases/latest/download/Race-n-Chase-Open-Beta-Win64.zip)

1. Extract the ZIP to its own writable folder, such as `C:\Games\Open Beta`. Keep your original classic PC installation of GTA III in a separate folder. Neither folder can be inside the other.
2. Open **GTA III Beta** for Open Beta, **Demo** for the E3 mission or **re3.exe** for Retail in 1.1. Newer builds call the game **rnc.exe**.
3. When the game asks for GTA III, select the original folder that contains both `data` and `models`. Keep it installed.

If setup reports missing or incompatible data, check that you selected the folder directly above `data` and `models`. Modified or missing files can also cause this message. Try a clean classic PC copy in a separate folder so you can keep your mods.

**Version compatibility.** The 1.1 download checks 18 original files in full. The [next build](CHANGELOG.md#unreleased) follows [FulGer’s Beta III setup](https://github.com/FulGerNet/III-beta/blob/v0.3.0/docs/installer.md). Choose a complete classic PC GTA III or clean re3 data folder. You don't need `gta3.exe`. Different files and archive layouts are accepted when the rebuilt game assets match exactly.

## Already installed?

[**Download Race'n'Chase Updater**](https://github.com/darkcenturies/race-n-chase/releases/latest/download/Race-n-Chase-Updater.exe)

Close the game and run the updater. If asked, select the **Open Beta** folder containing `re3.exe` (1.1) or `rnc.exe` (newer builds). Only the game asks for your original GTA III folder on first launch. The updater downloads what you need and keeps your saves, settings and custom mods.

The next Windows build uses `rnc.exe` in the same folder. Let Race'n'Chase Updater 1.1-R2 or later move the game and update the supplied shortcuts. If you made your own shortcuts, point them at `rnc.exe` and keep their arguments. For 1.1 use `re3.exe` in the examples below.

<details>
<summary>Manual updates and other downloads</summary>

If you prefer to update by hand, open the [latest release](https://github.com/darkcenturies/race-n-chase/releases/latest) and check which versions the manual patch supports. Extract the patch separately and follow `Instructions.txt`. Race'n'Chase Updater handles this automatically.

If your version has no manual patch, follow the [player guide](mods/open_beta/Read%20Me.txt) to move your saves and mods to a fresh installation. Keep your old folder until you’ve checked the new one.

GitHub’s **Source code** downloads are for developers. Players only need one of the two downloads above.

</details>

[Watch the trailer](https://youtu.be/uPg8pPWMj1I) · [Changelog](CHANGELOG.md) · [Player guide](mods/open_beta/Read%20Me.txt) · [Mod source code](mods/open_beta/native)

<details>
<summary>Settings, mod presets and saves</summary>

### Updating an existing installation

The updater checks your files before making changes. If it cannot verify your installation, it stops. If you have no game installed, you can select an empty folder and click **Install**.

**Development build** means your installed files match a recorded local build. The updater only replaces a development build when the release explicitly supports it.

### CLEO scripts

Open Beta uses [CLEO Redux for re3 x64](https://re.cleo.li/docs/en/installation.html). Use trusted re3-compatible JavaScript or TypeScript scripts in `cleo`, and launch with the supplied shortcuts or `rnc.exe`. [CLEO 5](https://github.com/cleolibrary/CLEO5) targets San Andreas. Its compiled `.cs` scripts and Win32 plugins cannot run in this player.

### Display and Extras

In Open Beta, Demo and Retail, open **Options → Display Setup** for brightness, draw distance, VSync, Limit FPS, motion blur, subtitles, wide screen and screen resolution.

Open **Options → Extras** for five more menus.

- **Graphics Setup** covers screen format, anti-aliasing, map memory usage, colour filters and rendering effects.
- **Gameplay** includes GPS, field of view, radio station lock, Full Map LOD and the density and spawn range of traffic and pedestrians.
- **Menus and Cutscenes** controls menu blur, the menu FPS limit, subtitle size, cutscene borders, cutscene blur and stop motion.
- **Advanced Controls** includes gamepad settings and configuration, joystick detection and the first-person camera.
- **Mod Loader** lets you manage mods, set priorities and choose whether to skip startup videos.

Under **Gameplay**, **Vehicle Spawn Range** and **Ped Spawn Range** start at 1× and can be raised independently to 3×. They control how far away traffic and pedestrians can appear. The density sliders control how many appear. In Classic, **Full Map LOD** starts off. Turn it on for the extended skyline and water horizon.

Retail starts at the original re3 draw distance, halfway along the **Draw Distance** slider. Move right for extra detail. The maximum reaches as far as the previous Retail default. The spawn range controls stay independent.

**Options → Extras → Mod Loader → Skip Startup Videos** is on by default for all profiles, including empty presets. Turn it off to restore the logo and title videos on the next launch. This shared setting leaves in-game scenes unchanged.

### Mod presets

Retail starts with mods off. Modifications still lists the full catalog. Open Beta and Demo share a separate mod list. See [where to put your mod files](https://github.com/thelink2012/modloader/blob/master/doc/readme/Readme.md#installing-modifications).

For a custom preset, close the game and add these lines to `race-n-chase.ini` beside `rnc.exe`. This example enables a mod installed in `modloader\My Sunset`.

```ini
[Preset.City Lights]
My Sunset=70
```

Run `rnc.exe --preset "City Lights"` to use that list. Change it in **Options → Extras → Mod Loader → Modifications**. Priorities range from 1 to 100. Zero disables a mod. Launching `rnc.exe` normally uses `[Mods]` again.

Retail and all its presets share eight save slots in `userfiles\classic`. Open Beta uses `userfiles\story` and Demo uses `userfiles\demo`. Keep each save with its matching `.darkel` file if present, for example `GTA3sf1.b` and `GTA3sf1.b.darkel`. Start in an empty slot after changing the map or missions.

</details>

<details>
<summary>What changes in Open Beta</summary>

Open Beta recreates earlier versions of Liberty City from footage, screenshots and community work. The map builds on [GTA 3 E3 2001 Edition 2.0][alex] and incorporates Portland scenery and pedestrians from [GTA3D’s *Back to the Streets*][gta3d]. Additional work includes maps, characters, scripts and interpretations of unfinished ideas.

The **Engine** rows describe Race'n'Chase. The other rows describe Open Beta.

| Category | Feature | What changes |
| --- | --- | --- |
| Engine | **Rendering and audio** | Race'n'Chase uses [librw][rw], [Hezkore’s Direct3D 9 backend](https://github.com/Hezkore/librw) and [OpenAL Soft](https://github.com/kcat/openal-soft). Game logic runs at 30 Hz independently of rendering. Moving headlights keep their glare aligned between frames, and motion blur follows frame timing. |
| Engine | **Graphics options** | Native-resolution widescreen, windowed and borderless modes, frame limits, VSync, anti-aliasing, trails, PS2-style transparency, colour filters and vehicle rendering options. Pedestrian and traffic density can be adjusted separately. |
| Engine | **Camera and controls** | First-person view, adjustable field of view, photo mode and gallery, key rebinding, automatic controller prompts, stick dead zones, vibration and separate aiming and look sensitivities. |
| Engine | **Driving** | GPS routing, radar zoom, radio icons, burst tyres, breakable windscreens, melee damage to vehicles and the option to shut off the engine by holding the exit button. |
| Engine | **Window focus** | Switching apps releases the mouse and mutes game audio until you return. The renderer restores vehicle lighting after a display reset. |
| Engine | **Classic game defaults** | Health regenerates up to 50 after a pause in damage when standing still or in a vehicle. Distant lights are on. Set HealthRegenerationUpToHalf or EnableDistantLights to 0 in `race-n-chase.ini` beside `rnc.exe` to turn either off. Open Beta keeps its own settings. |
| Engine | **Mod Loader** | [LINK/2012’s Mod Loader][ml] and [Cowboy-69’s re3 port][loader] let you add loose folders, set priorities and switch mods under **Options → Extras → Mod Loader → Modifications**. Priority defaults to **50**. Higher numbers win file conflicts, and **0** disables the mod. At equal priority the last folder alphabetically wins for the same file or named texture. Texture patches apply after the full dictionary at that priority. Priority edits apply during play. Grouped switches remember which parts you selected. |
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
| Missions | **Save compatibility** | The engine fixes false corruption warnings on valid saves and checks save records before loading. Darkel progress stays in a separate file beside the save. |
| Missions | **Story Mission Revisions** | Places a Sentinel in the opening getaway, adjusts script heights around Liberty Campus and adds Donald Love’s silent butler to the rooftop scene.<br><sub>Beta Story Cars · Campus Story Heights · Donald Love's Butler</sub> |
| Missions | **Catalina’s Escape** (upcoming) | In Story, clear the five guards at the dam and reach Maria. Once Claude raises his pistol, use **Fire** for a headshot or hold **Move Back** for just over half a second to walk away and leave Catalina for the police. Release held controls first. The choice waits for you. Both endings lead to the same reward and credits. |
| Missions | **Luigi’s missions** | The docks encounter uses a pink Perennial, revised character positions and a camera that switches to a higher angle if you block the shot. *Drive Misty for Me* gives you 90 seconds to reach Joey’s. *The Fuzz Ball* lets all eight passengers board one bus or coach. *Luigi’s Girls* supports either pickup order.<br><sub>Luigi's Girls</sub> |
| Missions | **Marty Chonks** | After *Drive Misty for Me*, a pager message and phone icon lead to the four Trenton jobs. The phone is available from 09:00 to 18:59.<br><sub>Marty Chonks Payphone</sub> |
| Missions | **Darkel Missions** | Two reconstructed jobs start at the tunnel with voiced briefings, close-ups and cane taps. *I Scream, You Scream* uses the ice-cream van sequence in place of the overlapping El Burro job. *Bad Business* gives you a rocket launcher and one minute to hit 20 targets. The first job unlocks the Magnum with 18 rounds and the second unlocks the Minigun with 200 rounds. Pager messages point you to refill pickups at the tunnel. |
| Missions | **Beta Paramedic** | *Crazy Ambulance* has 15 levels. Leaving hospital radio range pauses the clock and hides patient markers. Levels 5 and 10 unlock health and adrenaline at your hideouts and let you restart at 6 and 11. Level 15 unlocks unlimited sprint. |
| Missions | **Scene Skip** | Press **Space**, **Enter**, left click or the controller's **Cross/A** button to fast-forward eligible Story dialogue and camera sequences. A new scene needs a fresh press. |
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
| Vehicles | **Taxis and paint** | Alpha Taxi, Checker Cabbie, larger roof lamps, yellow taxi sign, dark wheels, sport rims, flexible RC antennas, GTA3D traffic colours and rebeldavid2010’s BCIA paints, including Manana Beta Pink.<br><sub>E3 Alpha Taxi · E3 Checker Cabbie · E3 Yellow Taxi Sign · GTA3D Car Colors · Dark Wheels · Sport Rims · Long RC Antennas</sub> |
| Vehicles | **Public transport** | The orange school bus seats eight visible passengers who board and leave through the stair door. The Felly Tours coach has its own livery and collision.<br><sub>E3 Alpha School Bus · E3 Felly Tours Coach</sub> |
| Vehicles | **Emergency and service vehicles** | Patrol car with continuous black trim and raised handles, blue Enforcer, ambulance, early helicopter and fire truck. The fire truck’s entire tank turns horizontally, the barrel tilts vertically and water sprays from the nozzle behind the cab.<br><sub>E3 Alpha Chopper · E3 Ambulance · E3 Blue Enforcer · E3 Fire Truck · E3 Patrol Car</sub> |
| Vehicles | **Other finishes** | Matte Dodo and helicopter panels, a revised RC Bandit shell, and flatter paint on the Flatbed, Barracks OL, Trashmaster and Rhino. |
| City | **City & Roads** | Toggle all 39 map components together. Turning the group back on restores your previous selection. |
| City | **Portland** | Revised Harwood pumps, Saint Mark’s terraces, Hepburn Heights blocks, Red Light District, Luigi’s frontage, cinema, Portland View hospital and shop windows. The hospital has warmer entrance lighting. Ammu-Nation gets its arrow and the Frozen Food Produce sign returns. Trenton keeps the retail building and nearby trees.<br><sub>Frozen Food Produce Sign · Harwood Pumps and Saint Marks Streets · Hepburn Heights and Red Light District · Portland View Hospital and Streets · E3 Ammu Nation Frontage · Portland Final/City · Portland Final/Hepburn · Portland Final/Placement · Portland Final/St Marks · Portland Final/Streets</sub> |
| City | **Chinatown** | Brick corner, green, crossing, stepped terraces, shop canopies and market. The corner beside the fire escapes uses the Classic building and collision.<br><sub>Chinatown Streets · Chinatown Brick Corner · Chinatown Green · Chinatown Terraces · Portland Final/Chinatown</sub> |
| City | **Staunton Island** | Bedford Point roads, divided Bedford Avenue, trees, shops, Liberty Memorial Coliseum, waterfront buildings, the mask statue, Torrington police headquarters and canal. Oicho-Kabu Casino gains a revised exterior, roof garden, lighting and collision.<br><sub>Bedford Avenue E3 · Bedford Avenue Trees · Bedford Point Roads · Beta Liberty Memorial Coliseum · Staunton Waterfront and Buildings · GTA 2000 Mask Statue · Torrington Police Headquarters</sub> |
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
| Interface | **Beta HUD** | On by default in both Beta modes. Restyled clock, cash, ammo, wanted stars, district names, timers and mission counters. Vehicle names are hidden. Mission Passed appears in green without the cash amount. Mission Failed, Busted and Wasted appear in red with gold shadows. Captions and warnings stay clear of results. |
| Interface | **Basic Money Font** | Optional. Changes the cash digits independently of HUD colours. Keeps menu fonts, subtitles and the leading-zero setting intact.<br><sub>Beta HUD Fonts</sub> |
| Interface | **Interface Artwork** | Adds shaded weapon icons, 11 blue character portraits and a pager with its own shell and LCD lettering.<br><sub>Beta Mission Portraits · Beta Pager · Beta Weapon Icons</sub> |
| Interface | **Radar** | Orange and blue city maps with a grey rim. Red world targets, green radar-only objectives and yellow mission routes.<br><sub>E3 City Radar Map · Gray Radar Rim · Orange Radar Map</sub> |
| Interface | **Blinking Blips** | Flashes objective triangles and squares every 600 ms without black outlines. |
| Interface | **Pager Help Messages** | Queues full-length tips alongside regular pages. A two-beep Bravo-style alert announces incoming messages. |
| Interface | **Loading Screens and Menus** | Adds blue loading art.<br><sub>Blue Loading Screens</sub> |
| Interface | **E3 GTA III Logo** | Shows the upper-left logo during play. It fades away for pager and help messages. |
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

</details>

## Build the engine

Install Visual Studio with **Desktop development with C++** and a Windows SDK, Git for Windows and CMake 3.21 or newer. Open Developer PowerShell in the repository root and run

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel 4
```

The first command downloads and verifies the [pinned dependencies](dependencies/dependencies.json). The second builds the Direct3D 9 engine with OpenAL audio. You can compile it without Python or any game files.

To play, make a separate copy of your classic GTA III PC installation. Copy these three files from `build\engine\src\Release` into that copy, beside the game's `data` folder, then run `re3.exe`.

- `re3.exe`
- `OpenAL32.dll`
- `libmpg123-0.dll`

<details>
<summary>Optional builds and tests</summary>

To include [Mod Loader](https://github.com/thelink2012/modloader) via its [re3 port](https://github.com/Cowboy-69/modloader), use a separate build directory.

```powershell
cmake -S . -B build/loader -A x64 -DRNC_BUILD_MODLOADER=ON
cmake --build build/loader --config Release --parallel 4
```

The loader and plugins appear in `build\loader\modloader\bin\Release`.

### Optional regional maps and colour shaders

The standard build keeps the original map dimensions. Use a fresh build directory
and add `-DRNC_EXPANDED_REGIONS=ON` to configure a 100 × 215 sector world with
12,288 model entries and 4,096 texture dictionary slots. For that build,
`CWaterLevel::SelectWaterGrid` selects a native water file and
`Regions::SelectRadarGrid` selects a registered 64-tile prefix. Supply the grid
centre in world coordinates. Passing a null file or prefix restores the original
grid. A map pack supplies the files and decides when to switch.

The [colour provider interface](src/engine/RncColourShader.h) accepts an optional
registered D3D9 pixel shader. It runs on the world image before the HUD.
The E3 colour filter takes priority when enabled.

## Open Beta binaries

This preset builds the player with its profile launcher, Mod Loader and the [Open Beta modules](mods/open_beta/native). It also needs the .NET Framework 4 C# compiler. CMake produces the binaries. The downloadable pack also includes mod assets and setup files.

```powershell
cmake --preset open-beta
cmake --build --preset open-beta
```

### Where to find a mod

The [XML registrations](mods/open_beta/modloader) describe each component to Mod Loader. The packager stores them in `engine/layout.gz`. To change a mod, look for its code or map data.

- **Scene Skip** is a plugin. CMake builds [SceneSkip.cpp](mods/open_beta/native/SceneSkip.cpp) into `SceneSkip.asi`. The [module list](mods/open_beta/native/extra.json) ties it to the menu entry.
- **Placement** is map data. The [component list](mods/open_beta/baseline/components.json) groups it under **City & Roads**. In the Windows download, its three `.ipl` files are under `modloader/City & Roads/Portland/Placement/data/maps`.

## Race'n'Chase Updater

Build the [updater](updater) separately with the .NET Framework 4 C# compiler. Choose an output folder without an existing updater.

```powershell
.\updater\build.ps1 -OutputDirectory build/updater
```

For a local development deployment, record the reviewed base tag, full merged source commit and SHA-256 of the installed `engine/manifest.json` after verifying the build. Use the values from the build record. This step is unnecessary for public installations.

```powershell
python -B -m tools.open_beta.development $game $baseTag $commit $inventory
```

The local receipt in `userfiles/development.json` identifies a build. It grants no permission to replace files. Only a strictly newer stable release whose notes explicitly list `Supersedes development: <commit> <inventory>` for that exact build can offer a transition. Use full lowercase hashes and one declaration per approved inventory. Review compatibility and confirm the release includes the local changes first. Keep private builds and their records out of public releases.

## Editing and testing

Edit [src](src) or [mods/open_beta](mods/open_beta). Each subsystem's `sources.txt` maps files into the build tree. Edit upstream changes in the corresponding `upstream.patch`. CMake regenerates the files under `build`.

[Check GTA III upstreams](https://github.com/darkcenturies/race-n-chase/actions/workflows/upstream.yml) runs every Monday and on demand. It flags changes for review and leaves the [pinned versions](dependencies/dependencies.json) unchanged. Check which project supplies each affected file before updating. For example, the build uses GTA Extended’s car code and Hezkore’s door hinges. Run the same check locally with `python tools/check_upstream.py` and an authenticated GitHub CLI.

Run `python -B -m unittest discover -s tests` in Developer PowerShell with Python 3.11+ and CMake on PATH. To reuse downloaded dependencies, set `RNC_CACHE_DIR` for tests or pass `-DRNC_CACHE_DIR=C:/path/to/cache` when configuring CMake.

</details>

<details>
<summary>Preparing a release</summary>

Keep game data, private inputs, saves and builds out of Git. Check licenses, upstream links, attribution and distribution rights. Scan the staged player before testing and distribution. Stop on any detection. Verify launch, saves and updates separately for Classic, Demo and Story. Keep automation builds out of the download. Publish only tested main with the owner's approval.

Set the release in the heading of the [player guide](mods/open_beta/Read%20Me.txt) before packaging. The builder uses it for the menu and the mounted version file. Check Options and its submenus against the release tag after extracting or updating.

Use Kalcor versioning separately for the game and updater. Keep compatible fixes on the current line and start a new one for a milestone. For each full version, combine all changes since the previous full version, including every R and RC release, in the changelog and release notes. Group related fixes, describe the final behavior once and keep the original entries below the summary.

Leave `1.1-RC1` marked as a prerelease. For the stable `1.1` release, verify updates from both `1.0-R9` and `1.1-RC1` with release candidates enabled and disabled. Check that switching channels never downgrades the game.

Verify Race'n'Chase Updater separately. Selective downloads start with **Race'n'Chase Updater 1.1**. Its first compatible correction is **1.1-R2**. Keep the same updater label and binary when only game files change.

Set the public label in `AssemblyInformationalVersion` in `updater/Program.cs`. Older updaters read four numbers from the release description. Encode the base, zero and revision in `AssemblyVersion`, counting the base release as revision one. The build checks that both values agree. Copy the build's updater label and the entire three-line HTML comment into the release notes. Keep the machine line inside the comment, on its own line, exactly once. Verify the published feed with the previous updater.

Always upload the verified Windows ZIP. Race'n'Chase Updater 1.1 reads its directory and checks the embedded inventory against the published hash. It requests new and changed files by byte range, including changes to the executable and symbols. Use the existing packager's single-volume ZIP format. Test an in-place upgrade against that exact file. If the server cannot serve ranges, the updater shows the size of the available patch or Windows ZIP before proceeding.

For an optional manual patch that keeps the same `rnc.exe`, generate one cumulative ZIP from verified releases. Include every supported starting version.

```powershell
python -B -m mods.open_beta.patch R4.zip output --to-version 1.0-R4 `
  --base 1.0=original.zip --base 1.0-R2=R2.zip --base 1.0-R3=R3.zip
```

Use the two download headings at the top of this README for release notes. Link the full ZIP and updater to the published tag. Put the manual patch and eligible versions in a collapsed section. Keep changes short and link the changelog for details.

Attach the full ZIP and verified updater. Include `Manifest SHA-256:` followed by the hash of the ZIP’s `engine/manifest.json` in the release description. If a cumulative ZIP is available, attach it and include its generated update lines. Keep the verified manifest hash for each shipped version in `ReleaseInventories` so it can still be recognized if the release is withdrawn.

</details>

## Credits

### Open Beta team

- **techvalkyrie** (project lead)
- **Norbi** (restoredguy)
- **Alex Moreau** (AlexMoreau888)
- **rebeldavid2010** (RomanianDavid)
- **FulGer** (FulGerNet)

### Community and engine credits

Built on [Hezkore’s re3][hez] and [x87’s GTA Extended][extended], with [Mod Loader][ml] and its [re3 port][loader].

Special thanks to the **re3** and [GTA3D][gta3d] teams and the mod authors.

[Credits and third-party notices](THIRD-PARTY-NOTICES.md)

[hez]: https://github.com/Hezkore/hez-gta-re3
[extended]: https://github.com/x87/gta-extended-2025
[loader]: https://github.com/Cowboy-69/modloader
[ml]: https://github.com/thelink2012/modloader
[gta3d]: https://www.moddb.com/mods/grand-theft-auto-3d/downloads/build-1-back-to-the-streets
[rw]: https://github.com/aap/librw
[alex]: https://drive.google.com/open?id=1GTOnIkTtBUtMadX7v3SHyKlgHgaAKgjT
[fusion]: https://github.com/ThirteenAG/WidescreenFixesPack/tree/35ba25ecf47c81332fdbd2c60e3facf5a7cb2c08/source/GTA3.FusionFix
