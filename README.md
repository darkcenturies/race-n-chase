# Race'n'Chase

**Race'n'Chase** is a Windows x64 modding framework for classic *Grand Theft Auto III*. It combines [Hezkore’s re3][hez] and [x87’s GTA Extended][extended]. You can play with your original PC game files and no mods enabled.

The first phase of our rollout pairs Race'n'Chase with the **Open Beta** modpack. We plan to follow it with **Open Alpha** and **expansions for GTA III**, all built on the same framework.

I encourage **re3 modders** to adopt Race'n'Chase as a shared base for new mods and ports.

## Engine changes from retail

- **Rendering and audio** — Race'n'Chase uses [librw][rw], [Hezkore’s Direct3D 9 backend](https://github.com/Hezkore/librw) and [OpenAL Soft](https://github.com/kcat/openal-soft). Game logic runs at 30 Hz independently of rendering. Moving headlights keep their glare aligned between frames, and motion blur follows frame timing.
- **Graphics options** — Native-resolution widescreen, windowed and borderless modes, frame limits, VSync, anti-aliasing, trails, PS2-style transparency, colour filters and vehicle rendering options. Pedestrian and traffic density can be adjusted separately.
- **Camera and controls** — First-person view, adjustable field of view, photo mode and gallery, key rebinding, automatic controller prompts, stick dead zones, vibration and separate aiming and look sensitivities.
- **Driving** — GPS routing, radar zoom, radio icons, burst tyres, breakable windscreens, melee damage to vehicles and the option to shut off the engine by holding the exit button.
- **Window focus** — Switching apps releases the mouse and mutes game audio until you return. The renderer restores vehicle lighting after a display reset.
- **Mod Loader** — [LINK/2012’s Mod Loader][ml] and [Cowboy-69’s re3 port][loader] let you add loose folders, set priorities and switch mods under **Options → Mod Loader → Modifications**. Grouped switches remember which individual parts you selected.
- **Live changes** — Models, textures, collision, handling, weather, audio and compatible scripts can refresh during play. Active scripts and loaded objects may keep the previous version until they reload. The engine reads relocated models from their actual archive positions.
- **Profiles** — The framework keeps original game files intact, caches prepared assets and separates saves. **Race'n'Chase (GTA III)** starts with an empty mod list. Open Beta uses a shared mod selection in the current source.
- **FusionFix** — Our adaptation of [ThirteenAG’s GTA III FusionFix][fusion] addresses timing, water rendering, visibility at steep camera angles, widescreen framing, display modes and input stalls with high-polling-rate mice. Options include subtitle size, menu frame rate, menu blur and a radio station lock.

## Open Beta modpack

Open Beta recreates earlier versions of Liberty City from footage, screenshots and community work. Our map builds on [Alex Moreau’s GTA 3 E3 2001 Edition 2.0][alex] and incorporates Portland scenery and pedestrians from [GTA3D’s *Back to the Streets*][gta3d]. Our own additions include maps, characters, scripts and interpretations of unfinished ideas.

[Combat](#combat-and-movement) · [Missions](#missions-and-side-jobs) · [Vehicles](#vehicles-and-driving) · [City](#liberty-city) · [Characters](#characters) · [Interface](#hud-radar-and-menus) · [Sound](#radio-dialogue-and-sound) · [Graphics](#weather-and-lighting)

This list covers the original modpack and later work. **†** marks additions in the [newer Collection source][collection]. **‡** marks optional local mods. Neither group is in the original 1.0 ZIP.

### Combat and movement

| Feature | What changes |
| --- | --- |
| **Police Door Cover** † | At two or more wanted stars, officers leaving a stopped patrol car can hold the open front doors for up to 3.4 seconds while facing an armed player. The doors keep their normal collision. |
| **Blood Splatter** † | Larger, faster blood sprays and more frequent, wider marks on the ground. |
| **Detached Heads** † | Eligible pedestrian heads can tumble and roll after a headshot or explosion. Shooting a detached head moves it again and produces a short blood spurt and impact sound. Blood Splatter controls the spray independently. |
| **Explosion Lighting** † | Blasts cast a warm flash on nearby surfaces that fades over roughly 0.7 seconds. The surface effect uses depth textures with MSAA off. |
| **Weapon Recoil** † | The shoulder, elbow and wrist kick up after a pistol shot and settle back. The camera and aim stay steady. |
| **Alpha Colt and Uzi** † | Early Colt .45 and Uzi models and a new Uzi texture, with the original weapon stats and collision. |
| **Player Walk** † | Hold **Left Alt** to walk, including diagonally or while holding sprint. Claude uses the Gang 1 unarmed walk. |
| **Manual Reload** | Press **R** to reload a supported weapon before the magazine is empty. |
| **Character Animations** | Gang members use Claude’s sprint animation at their own running pace. The sideways hand pose also applies to NPCs holding one-handed weapons. |
| **Shoulder aiming** † | The AK and shotgun regain the over-the-shoulder view, reticle and camera zoom when aiming on foot. |

### Missions and side jobs

- **Save compatibility** † — The newer Collection fixes false corruption warnings on valid classic saves and checks save records before loading. Darkel progress stays in a separate file beside the save.
- **Story Mission Revisions** puts a Sentinel in the opening getaway, adjusts script heights around Liberty Campus and adds Donald Love’s silent butler to the rooftop scene.
- **Luigi’s missions** — The docks encounter uses a pink Perennial, revised character positions and a camera that switches to a higher angle if you block the shot. *Drive Misty for Me* gives you 90 seconds to reach Joey’s. *The Fuzz Ball* lets all eight passengers board one bus or coach. *Luigi’s Girls* supports either pickup order.
- **Marty Chonks** — After *Drive Misty for Me*, a pager message and phone icon lead to the four Trenton jobs. The phone is available from 09:00 to 18:59.
- **Darkel Missions** — Two reconstructed jobs start at the tunnel with voiced briefings, close-ups and cane taps. *I Scream, You Scream* uses the ice-cream van sequence in place of the overlapping El Burro job. *Bad Business* gives you a rocket launcher and one minute to hit 20 targets. The first job unlocks the Magnum with 18 rounds and the second unlocks the Minigun with 200 rounds. Pager messages point you to refill pickups at the tunnel.
- **Beta Paramedic** — *Crazy Ambulance* has 15 levels. Leaving hospital radio range pauses the clock and hides patient markers. Levels 5 and 10 unlock health and adrenaline at your hideouts and let you restart at 6 and 11. Level 15 unlocks unlimited sprint.
- **Scene Skip** speeds through eligible conversations and scripted camera sequences. **Beta Credits** restores the cutscene borders and end-credit lettering, extends Maria’s closing speech and keeps the music playing beneath it.
- **Trainer** — **Alt+Z** opens the trainer. Change the hotkey, spawn vehicles or jump to locations including Bedford Avenue and Darkel’s tunnel.

### Vehicles and driving

| Feature | What changes |
| --- | --- |
| **Esperanto hydraulics** | Tap **Horn** to raise or lower the front axle. Use the right stick or secondary vehicle axes to adjust the two front corners. The rear suspension responds to weight transfer. Leaving the car resets the suspension. |
| **E3 Space Paint** † | The Space in the **Blista** slot uses the Blista’s eight paint combinations. The main body and lower panels take separate colours instead of fixed purple and grey. |
| **Manana Horn** † | The regular Manana uses the mission car’s horn sample and pitch. |
| **Yakuza Stinger Trim** † | Intact bonnet and boot badges match the damaged panels. Door handles use the secondary paint while mirrors stay separate. |
| **Liberty City Plates** † | Early LC plates appear on compatible vehicles, including the Banshee and Kuruma, with support for damaged panels. |
| **Headlight Lens Flares** † | Working headlights produce lens reflections as a car approaches head-on. They fade with distance and angle and disappear behind obstructions. Road lighting stays independent. |
| **Beta Vehicle Handling** | Changes driving characteristics independently of the vehicle models and paint. |
| **Vehicle Finish** | Flat body paint, dark glass, the archived GTA3D reflection texture and optional vehicle lighting. The Esperanto has glossier paint, the Stretch has a navy finish, and aircraft use matte surfaces. Interiors draw before the glass. |
| **Emergency lighting** | Stronger red and blue police flashes and larger pools of reflected emergency light on the road. |

**Beta Vehicles** includes the following replacements and variants.

- **Civilian traffic** — Ariant, Hachura, Space, pickup, Alpha Transit in the Pony slot, olive Humvee with a silver bumper, Securicar, wingless and tall-wing Dyablos, and the Diablo Infernus with flame decals.
- **Taxis and paint** — Alpha Taxi, Checker Cabbie, larger roof lamps, yellow taxi sign, dark wheels, sport rims, flexible RC antennas, GTA3D traffic colours and RomanianDavid’s BCIA paints, including Manana Beta Pink.
- **Public transport** — The orange school bus seats eight visible passengers who board and leave through the stair door. The Felly Tours coach has its own livery and collision. The newer build uses one paint combination in place of the earlier eight. †
- **Emergency and service vehicles** — Patrol car with continuous black trim and raised handles, blue Enforcer, ambulance, early helicopter and fire truck. The fire truck’s entire tank turns horizontally, the barrel tilts vertically and water sprays from the nozzle behind the cab.
- **Other finishes** — Matte Dodo and helicopter panels, a revised RC Bandit shell, and flatter paint on the Flatbed, Barracks OL, Trashmaster and Rhino.

### Liberty City

**City & Roads** groups 39 map components. You can turn the group off and restore your chosen parts together.

- **Portland** — Revised Harwood pumps, Saint Mark’s terraces, Hepburn Heights blocks, Red Light District, Luigi’s frontage, cinema, Portland View hospital and shop windows. The hospital has warmer entrance lighting. Ammu-Nation gets its arrow and the Frozen Food Produce sign returns. Trenton keeps the retail building and nearby trees.
- **Chinatown** — Brick corner, green, crossing, stepped terraces, shop canopies and market. Later revisions rebuild the shops under the elevated railway, close the alley, realign fire escapes and restore distant façades. †
- **Portland construction** — Cyan scaffolds, weathered street supports, Liberty Construction lettering on both street-facing sides, and separate backs for the rooftop posters at Luigi’s. †
- **Staunton Island** — Bedford Point roads, divided Bedford Avenue, trees, shops, Liberty Memorial Coliseum, waterfront buildings, the mask statue, Torrington police headquarters and canal. Oicho-Kabu Casino gains a revised exterior, roof garden, lighting and collision. Later revisions reconnect the Bedford shop row and repair the police forecourt and canal edges. †
- **Liberty Campus** — Reworked ground levels, courtyard, materials, southern buildings, tower roof, tree placement and distant models.
- **Shoreside Vale and transit** — Airport scenery, open steelwork and exposed sleepers on the elevated railway, taller guardrails, a silver train and early subway artwork.
- **Street details** — Early tree textures, city props, mixed district lighting and yellow classified pages on street newspapers.
- **Big Ass Bagels** † replaces the coffee stand with a flat wheeled cart, blue signs, pale panels and a dark cabinet. Both intact and damaged versions use smaller front wheels and larger rear wheels based on the fire truck’s rimless design. The original mission triggers and collision remain.
- **Gold Bullion** † gives the bars in *Bullion Run* a warmer gold finish with less grey reflection. D-Ice still calls the load platinum and the mission rules stay the same.
- **Donkey Does Dallas** † restores the reconstructed magazine title on top of the stack while keeping the original edges and surrounding artwork.
- **Canopy Shadows** ‡ adds tree canopy shading to selected areas. **Petrol Advertising** ‡ replaces advertising artwork in street and subway textures.

### Characters

- **Beta Claude** — The default jacket, Alex Moreau’s model, Beta 1–5, Late Beta, the original Claude and custom skins in Player Setup. The selected look carries through prison outfits and cutscenes.
- **Beta Cast** — Early Luigi, Maria, Donald Love, the trailer robber, Catalina’s black and TV outfits, 8-Ball’s early face and plain prison clothes, Joey’s regular outfit in his second character slot and optional Alpha Misty.
- **Pedestrians** — GTA3D pedestrians, early Mafia, Colombian and Diablo pairs, Zaibatsu in the Triad slots, the patrol officer, firefighter, pre-release FBI agents and the pink jacket, skirt and heels at the docks.
- **Cartel Summer D** ‡ supplies alternate models and textures for both Colombian gang members.

### HUD, radar and menus

- **Beta HUD** — Restyled clock, cash, ammo, wanted stars, district names, timers and mission counters. Vehicle names are hidden. Mission Passed appears in green without the cash amount. Mission Failed, Busted and Wasted appear in red with gold shadows. Captions and warnings stay clear of results.
- **Basic Fonts** changes the cash digits independently of HUD colours. **Interface Artwork** adds shaded weapon icons, 11 blue character portraits and a pager with its own shell and LCD lettering.
- **Radar** — Orange and blue city maps with a grey rim. Red world targets, green radar-only objectives and yellow mission routes. **Blinking Blips** flashes objective triangles and squares every 600 ms without black outlines. The newer build uses white mission highlights and restores the player arrow. †
- **Pager Help Messages** queues full-length tips alongside regular pages. A two-beep Bravo-style alert announces incoming messages.
- **Loading Screens and Menus** adds blue loading art. **Beta Menu Colours** starts **off**. Enable it for recoloured main menu, Options, Start Game and controls backgrounds.

### Radio, dialogue and sound

- **Radio and Dialogue** — Alternate Head Radio and Lips 106 mixes, the PS2 police scanner, Asuka’s original Mafia reference in *Under Surveillance* and Catalina’s longer line in *The Exchange*.
- **Sound Effects** — Early and teaser-based sound banks, the M16 sample pair for the Uzi, six panel impacts and five heavier crash sounds. The retail carjacking voice stays in place.
- **Street Musicians** — Buskers play near the Belleville Park monument without requiring story progress. Interrupted performers can return when the area clears.

### Weather and lighting

- **Beta Timecycle** changes the sky, fog and lighting through the day. **World Appearance** covers early weather, particles and water. Daylight clouds blend into the sky without grey edges.
- **E3 Color Filter** grades daylight, sunset and night separately. The newer grade warms midtones and deepens shadows while retaining bright pavement detail. †
- **E3 Ambient Occlusion** adds depth-based contact shading on supported hardware with MSAA off. **E3 Lit Tiles** brightens selected surfaces and glass entrances.
- **E3 Light Glows** enlarges halos around lights, traffic signals and billboards while softening amber streetlamps. **No Light Streaks** starts off and can remove trails independently of glows and reflections.
- **No Camera Shake** removes impact and explosion shake and its extra blur while preserving controller rumble, scripted cameras and ordinary motion blur.

<details>
<summary>Original Open Beta inventory · 35 switches and 128 components and variants</summary>

| Mod | Components |
| --- | --- |
| **Basic Fonts** | Beta HUD Fonts |
| **Beta Cast** | Catalina TV Outfit, Beta Joey, 8-Ball Plain Prison Outfit, Alpha Misty, Beta Donald Love, Keep Player Outfit, Beta Characters, Catalina Black Outfit |
| **Beta Claude** | Alex's Beta Claude |
| **Beta HUD** | Beta HUD |
| **Beta Menu Colours** | Beta Menu Colours |
| **Beta Timecycle** | E3 Weather |
| **Beta Vehicle Handling** | Beta Vehicle Handling |
| **Beta Vehicles** | E3 Alpha Chopper, E3 Alpha Humvee, E3 Alpha School Bus, E3 Alpha Taxi, E3 Alpha Transit, E3 Ambulance, E3 Ariant, E3 Blue Enforcer, E3 Checker Cabbie, E3 Diablo Infernus, E3 Felly Tours Coach, E3 Fire Truck, E3 Hachura, E3 Patrol Car, E3 Pickup, E3 Securicar, E3 Space, E3 Yellow Taxi Sign, GTA3D Car Colors, E3 Dyablo, Red Tall-wing Dyablo, Dark Wheels, Sport Rims, Long RC Antennas |
| **Blinking Blips** | Blinking Blips |
| **Character Animations** | GTA III Gang Sprint, Sideways Hand Animation |
| **City & Roads** | Bedford Avenue E3, Bedford Avenue Trees, Bedford Point Roads, Beta Liberty Campus, Beta Liberty Memorial Coliseum, Chinatown Streets, Early City Props, Early Subway Artwork, Early Tree Textures, Frozen Food Produce Sign, Harwood Pumps and Saint Marks Streets, Hepburn Heights and Red Light District, Portland View Hospital and Streets, Shoreside Scenery and Airport, Staunton Waterfront and Buildings, Chinatown Brick Corner, Chinatown Green, Chinatown Terraces, E3 Ammu Nation Frontage, E3 Elevated Railway, E3 Silver Train, GTA 2000 Mask Statue, Mixed Lighting, Portland Final/Chinatown, Portland Final/City, Portland Final/Hepburn, Portland Final/Placement, Portland Final/St Marks, Portland Final/Streets, Torrington Police Headquarters, Yellow Street Newspaper, Oicho-Kabu Casino, Campus Courtyard, Campus Ground, Campus Materials, Campus Roofs, Campus South, Campus Tower Roof, District |
| **E3 Ambient Occlusion** | E3 Ambient Occlusion |
| **E3 Color Filter** | E3 Color Filter |
| **E3 Light Glows** | E3 Light Glows |
| **E3 Lit Tiles** | E3 Lit Tiles |
| **No Camera Shake** | No Camera Shake |
| **No Light Streaks** | No Light Streaks |
| **FusionFix** | FusionFix for re3 |
| **Interface Artwork** | Beta Mission Portraits, Beta Pager, Beta Weapon Icons |
| **Loading Screens and Menus** | Blue Loading Screens |
| **Manual Reload** | Manual Reload |
| **Beta Credits** | Beta Credits |
| **Beta Paramedic** | Beta Paramedic |
| **Darkel Missions** | Darkel Missions |
| **Scene Skip** | Scene Skip |
| **Pager Help Messages** | Pager Help Messages |
| **Pedestrians** | Beta Fireman, E3 Patrol Officer, Early Colombians, Early Diablos, Early Mafia, GTA 3D Peds, Pink Jacket and Heels, Pre-release FBI Agents, Zaibatsu |
| **Radar** | E3 City Radar Map, Gray Radar Rim, Orange Radar Map |
| **Radio and Dialogue** | PS2 Cutscene Dialogue, Beta Radios Lite, PS2 Police Radio |
| **Sound Effects** | Beta Sound Effects, Teaser Sound Effects |
| **Story Mission Revisions** | Beta Story Cars, Campus Story Heights, Donald Love's Butler, Luigi's Girls, Marty Chonks Payphone |
| **Street Musicians** | Street Musicians |
| **Trainer** | Trainer |
| **Vehicle Finish** | Beta Vehicle Lighting, Dark Vehicle Glass, E3 Flat Vehicle Paint, GTA3D Car Reflections |
| **World Appearance** | Beta Particles, Beta Water, Early Weather |

</details>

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
