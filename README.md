# Race'n'Chase

**Race'n'Chase** is a Windows x64 modding framework for classic *Grand Theft Auto III*. It combines [Hezkore’s re3][hez] and [x87’s GTA Extended][extended]. You can play with your original PC game files and no mods enabled.

The first phase of our rollout pairs Race'n'Chase with the **Open Beta** modpack. We plan to follow it with **Open Alpha** and **expansions for GTA III**, all built on the same framework.

We encourage **re3 modders** to adopt Race'n'Chase as a shared base for new mods and ports. The GTA III community deserves a modern engine built for modding, and it’s here.

## Engine changes from retail

- **Rendering and audio** use [librw][rw], [Hezkore’s Direct3D 9 backend](https://github.com/Hezkore/librw) and [OpenAL Soft](https://github.com/kcat/openal-soft). Game logic runs at 30 Hz independently of the rendering frame rate.
- **Display and controls** add widescreen support, windowed play, controller options, camera improvements and photo mode.
- **Visual fixes** keep headlight glare aligned with moving vehicles and correct motion blur between rendered frames. The streaming system reads replacement models from their actual archive positions.
- **In-game mod management** builds on [LINK/2012’s Mod Loader][ml] and [Cowboy-69’s re3 port][loader]. Drop in replacement folders, set their priority and switch mods from **Options → Mod Loader → Modifications**.
- **Live updates** refresh models, textures, collision, handling, weather, audio and script changes. Active scripts and streamed objects can finish using the previous version until they reload.
- **Profiles** keep original files intact, cache prepared assets between launches and separate saves from the base game. **Race'n'Chase (GTA III)** starts with an empty mod list.

## Open Beta modpack

Open Beta recreates earlier versions of Liberty City from pre-release footage and screenshots. We built on Portland scenery and pedestrian models from [GTA3D’s *Back to the Streets*][gta3d] and [other community work](CREDITS.md#community-contributions). We added map edits, characters and scripts, including our take on Darkel’s jobs.

### Missions and gameplay

- **Story Mission Revisions** swaps the opening Kuruma with a Sentinel, revises three Luigi sequences and adds a pink Perennial, new dockside camera angles, campus height corrections, Donald Love’s butler and Marty Chonks’ daytime payphone marker.
- The **Darkel Missions** pack adds *Cold Reception* and *Business Is Bad*, with new dialogue, an ice-cream van, a timed rocket-launcher challenge and Magnum and Minigun rewards.
- **Beta Paramedic** replaces the side job with 15 levels of *Crazy Ambulance*. Stay within dispatch range to earn health, adrenaline and unlimited sprint.
- **Scene Skip** speeds through scripted conversations and camera sequences. **Beta Credits** changes the ending credits and audio mix.
- **Manual Reload** lets you press **R** before the magazine is empty. **Character Animations** changes gang sprinting and the one-handed firing pose.
- **Street Musicians** adds buskers. The **Trainer** includes a Bedford Avenue destination.

### Liberty City and vehicles

- **City & Roads** changes Portland’s street layouts, terraces, shops, hospital and lighting. Staunton gets a divided Bedford Avenue, a rebuilt Liberty Campus, revised waterfront, coliseum, Torrington police headquarters and Oicho-Kabu Casino. Airport scenery, the elevated railway, train, subway artwork, trees and street props also change.
- The **Beta Vehicles** pack brings back early cars, taxis, emergency vehicles, buses and a helicopter. The school bus has passengers and a working stair door. The fire truck has a moving nozzle and a revised water jet.
- **Beta Vehicle Handling** changes how vehicles drive. **Vehicle Finish** controls paint, reflections, tinted glass and vehicle lighting.

### Characters

- **Beta Claude** adds the early jacket, Alex Moreau’s model, five Beta looks, Late Beta and custom skins in Player Setup.
- **Beta Cast** changes Luigi, Maria, Joey, Donald Love, the trailer robber, Catalina and 8-Ball. Alpha Misty is optional. It also changes how outfits carry into cutscenes and prison scenes.
- **Pedestrians** adds GTA3D pedestrians, early gang members, police, firefighters, FBI agents and the pink-jacket pedestrian.

### Interface and sound

- **Beta HUD** revises counters, district names and objective colours, hides vehicle names and uses green success messages and red failure messages with gold shadows.
- **Basic Fonts**, **Beta Menu Colours**, **Interface Artwork** and **Loading Screens and Menus** change the lettering, palette, mission portraits, weapon icons, pager and blue loading screens.
- **Radar** offers orange and blue map artwork with a grey rim. **Blinking Blips** makes objectives flash every 600 ms. **Pager Help Messages** queues tips alongside incoming messages.
- **Radio and Dialogue** changes Head Radio and Lips 106, adds the PS2 police scanner and restores PS2 dialogue for Asuka and Catalina. **Sound Effects** combines early effects and teaser audio.

### Graphics and fixes

- **Beta Timecycle** changes the sky, fog and lighting throughout the day. **World Appearance** changes water, particles and weather.
- **E3 Color Filter**, **E3 Ambient Occlusion**, **E3 Lit Tiles** and **E3 Light Glows** separately control colour grading, contact shadows, illuminated tiles and halos around lights, signals and billboards.
- **No Camera Shake** removes impact shake and its extra blur. **No Light Streaks** disables light trails and starts off.
- **FusionFix** adapts [ThirteenAG’s GTA III FusionFix][fusion] for re3. It fixes timing, water rendering, visibility at steep camera angles, widescreen framing, display modes and input stalls with high-polling-rate mice.

<details>
<summary>All 128 components and variants by mod</summary>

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
[gta3d]: https://www.moddb.com/mods/grand-theft-auto-3d/downloads/build-1-back-to-the-streets
[fusion]: https://github.com/ThirteenAG/WidescreenFixesPack/tree/35ba25ecf47c81332fdbd2c60e3facf5a7cb2c08/source/GTA3.FusionFix
