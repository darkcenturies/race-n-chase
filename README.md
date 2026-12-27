# Race'n'Chase

**Race'n'Chase** is a Windows x64 engine and modding framework for classic *Grand Theft Auto III*. It brings together [Hezkore’s re3][hez] and [x87’s GTA Extended][extended] with a built-in Mod Loader. Play the original campaign, put together your own selection of mods or choose a modpack with its own take on Liberty City.

The engine handles rendering, controls, saves and mod loading. Modpacks can change everything from the people on the street to the missions you play. Modders can use the same [engine and build tools](docs/BUILDING.md) for new projects and re3 ports.

[Getting started](#getting-started) · [Modpacks](#modpacks) · [Engine features](#engine-features) · [Mod presets](#mod-presets) · [Updates](#updating-racenchase) · [Credits](#credits)

## Getting started

Extract the Windows ZIP into a new writable folder outside your classic PC GTA III installation. On first launch, select the folder containing your original game. Keep it installed. Race'n'Chase reads the original files in place and builds the modified files in a separate cache.

Open **re3.exe** for **Classic**. On a fresh install, Classic starts with all mods off. To play a modpack, use its shortcut in the same folder.

## Modpacks

### Open Beta modpack

**Open Beta** recreates Liberty City as it appeared during GTA III’s development. Explore the early shopfronts of Portland, the rebuilt streets around Liberty Campus and the airport in Shoreside Vale. The pack also changes pedestrians, vehicles, weather, the HUD and parts of the campaign.

The map builds on [Alex Moreau’s GTA 3 E3 2001 Edition 2.0][alex] and incorporates Portland scenery and pedestrians from [GTA3D’s *Back to the Streets*][gta3d]. We use footage and screenshots to reconstruct missing details and interpret unfinished ideas.

- **GTA III Beta** starts Story, the full campaign with Open Beta’s changes.
- **Demo** starts the E3 demonstration mission.

Both shortcuts share your selection of mods. Each keeps its own settings and saves. [Explore Open Beta’s features](#open-beta-features).

### GTA III Forever

**Forever** gives Liberty City a different look with Harbor Nights lighting, weather and colour settings. New profiles start with PixelGFX, Harbor Night Menus and Harbor Night HUD enabled.

In builds that include Forever, open **GTA III Forever**. It keeps its own settings and saves.

### Future modpacks

**Open Alpha** and other GTA III expansions are possible additions. Open Alpha is not included in the current build.

## Engine features

To try PixelGFX in Classic, turn MSAA off first, then enable PixelGFX under **Options → Mod Loader → Modifications**.

**Options → Mod Loader → Skip Startup Videos** is on by default for all profiles, including empty presets. It skips only the logo and title videos before the main menu. Turn it off to restore each profile’s original startup behavior on the next launch. The setting is shared across profiles. In-game scenes still play normally.

Under **Display**, **Vehicle Spawn Range** and **Ped Spawn Range** start at 1× and can be raised independently to 3×. They control how far away traffic and pedestrians can appear. The density sliders control how many appear. **Full Map LOD** keeps distant low-detail buildings visible by default. Switch it off to use each model’s original distance limit while keeping the same nearby detail and water horizon.

| Category | Feature | What changes |
| --- | --- | --- |
| Engine | **Rendering and audio** | Race'n'Chase uses [librw][rw], [Hezkore’s Direct3D 9 backend](https://github.com/Hezkore/librw) and [OpenAL Soft](https://github.com/kcat/openal-soft). Game logic runs at 30 Hz independently of rendering. Moving headlights keep their glare aligned between frames, and motion blur follows frame timing. |
| Engine | **Graphics options** | Native-resolution widescreen, windowed and borderless modes, frame limits, VSync, anti-aliasing, trails, PS2-style transparency, colour filters and vehicle rendering options. Pedestrian and traffic density can be adjusted separately. |
| Engine | **Camera and controls** | First-person view, adjustable field of view, photo mode and gallery, key rebinding, automatic controller prompts, stick dead zones, vibration and separate aiming and look sensitivities. |
| Engine | **Driving** | GPS routing, radar zoom, radio icons, burst tyres, breakable windscreens, melee damage to vehicles and the option to shut off the engine by holding the exit button. |
| Engine | **Window focus** | Switching apps releases the mouse and mutes game audio until you return. The renderer restores vehicle lighting after a display reset. |
| Engine | **Classic game defaults** | Health regenerates up to 50 after a pause in damage when standing still or in a vehicle. Distant lights are on. Set HealthRegenerationUpToHalf or EnableDistantLights to 0 in `race-n-chase.ini` beside `re3.exe` to turn either off. Open Beta keeps its own settings. |
| Engine | **Mod Loader** | [LINK/2012’s Mod Loader][ml] and [Cowboy-69’s re3 port][loader] let you add loose folders, set priorities and switch mods under **Options → Mod Loader → Modifications**. Priority defaults to **50**. Higher numbers win file conflicts, and **0** disables the mod. At equal priority the last folder alphabetically wins for the same file or named texture. Texture patches apply after the full dictionary at that priority. Priority edits apply during play. Grouped switches remember which parts you selected. |
| Engine | **Live changes** | Models, textures, collision, handling, weather, audio and compatible scripts can refresh during play. Active scripts and loaded objects may keep the previous version until they reload. The engine reads relocated models from their actual archive positions. |
| Engine | **Profiles** | The framework keeps original game files intact, caches prepared assets and separates saves. **Race'n'Chase** starts with an empty mod list. Custom presets share Classic saves. |
| Engine | **FusionFix** | Our adaptation of [ThirteenAG’s GTA III FusionFix][fusion] addresses timing, water rendering, visibility at steep camera angles, widescreen framing, display modes and input stalls with high-polling-rate mice. Options include subtitle size, menu frame rate, menu blur and a radio station lock.<br><sub>FusionFix for re3</sub> |
## Updating Race'n'Chase

Close the game. Engine updates and repacked mods ship together in a complete player ZIP so `re3.exe`, `re3.pdb`, libraries and bundled mods stay in sync. Keep the original folder for rollback.

### Windows updater

Open **Race-n-Chase-Updater.exe**. It checks [GitHub Releases](https://github.com/darkcenturies/race-n-chase/releases) automatically. Private releases require a signed-in GitHub CLI account with read access.

The updater remembers your game folder and looks beside itself and in `%USERPROFILE%\Games\Race-n-Chase`. If prompted, select the folder containing `re3.exe`. Use **Settings** to change folders or include pre-releases.

Select **Update** to download and verify the release. Review any warnings before installation. The updater creates a new folder alongside the original, carries over supported saves, settings and custom mods, and remembers the new folder. Select **Open game folder** when it finishes.

### Manual update

Download the matching `.zip`, `.zip.sha256` and `.manifest.json` from the same [release](https://github.com/darkcenturies/race-n-chase/releases). In PowerShell, run `Get-FileHash .\Race-n-Chase-Open-Beta-Win64.zip -Algorithm SHA256` using the actual ZIP name. Compare the result with the published SHA-256. Stop if it differs.

1. Extract the verified ZIP into a new writable folder outside classic GTA III. Leave the old installation intact.
2. Copy your profile folders from `userfiles` into the new `userfiles`. Keep each save with its matching `.darkel` file if present. Bring over `re3.ini` if present and merge your settings and preset sections into the new `race-n-chase.ini`, keeping new defaults.
3. Copy your own mod folders individually into `modloader`. Keep the release's bundled files and hidden `.data` folder. Check script and plugin compatibility before reinstalling them.

Launch `re3.exe` from the new folder and check your profiles. If maps or missions changed, test in an empty slot. To roll back, close the game and launch the original copy. Saves made after the update stay in the new folder.

### What are the `.patch` files?

Some bundled mods share most of their data with the original game. For example, `menu.txd.patch` holds the extra data Race'n'Chase needs to rebuild the modified menu textures. The game combines it with existing assets automatically. Leave the `.patch` files and the hidden `modloader/.data` folder in place. You can still install your own loose mods through Mod Loader.

## Mod presets

A preset lets you switch between lists of mods without changing your usual setup. Double-click **re3.exe** for your usual list (`[Mods]`). **GTA III Beta** and **Demo** share a separate mod list.

Mod Loader is included. See [where to put your mod files](https://github.com/thelink2012/modloader/blob/master/doc/readme/Readme.md#installing-modifications).

1. Close the game. Open `race-n-chase.ini` beside `re3.exe` and add `[Preset.City Lights]` on a new line at the end. Save the file.
2. In File Explorer, open the game folder, type `cmd` in the address bar and press Enter. Run `re3.exe --preset "City Lights"`.
3. Pick mods under **Options → Mod Loader → Modifications**. An empty preset starts with everything off. Quit normally to save your choices to that preset.

Run the same command to use or change the preset. Each named preset starts with a copy of your Classic settings and saves its own changes from then on. Demo and Story each keep their own settings across changes to the enabled mods. To remove a preset, delete its heading and the lines beneath it, stopping before the next heading. Your mod files and saves stay in place.

**Saves are shared across your usual list and all custom presets.** If you change missions or the map, start a new game in an empty slot. Load older saves with the mods you used to create them. [More about priorities and saves](docs/BUILDING.md#mod-presets).

## Changes from retail GTA III

See [engine features](#engine-features) for changes shared across profiles.

### Open Beta features

The standalone Open Beta build includes **53 switches**. You’ll find [FusionFix](#engine-features) in the engine table. See the [original 35 switches and their 128 components and variants](docs/COMPONENTS.md) and [18 additional mods](standalone/additions.json).

**†** marks further changes in the [Collection source][collection] outside this standalone build.

| Category | Feature | What changes |
| --- | --- | --- |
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
| Interface | **Beta HUD** | On by default in both Beta modes. Restyled clock, cash, ammo, wanted stars, district names, timers and mission counters. Vehicle names are hidden. Mission Passed appears in green without the cash amount. Mission Failed, Busted and Wasted appear in red with gold shadows. Captions and warnings stay clear of results. |
| Interface | **Basic Money Font** | Optional. Changes the cash digits independently of HUD colours. Keeps menu fonts, subtitles and the leading-zero setting intact.<br><sub>Beta HUD Fonts</sub> |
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

## Credits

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
