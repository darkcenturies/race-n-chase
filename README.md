# Race'n'Chase

**Play classic Grand Theft Auto III, step into the E3 demo, or take the early look of Liberty City through the full campaign.**

Race'n'Chase is a Windows x64 engine for GTA III built on **re3** through [Hezkore’s fork][hez] and [x87’s GTA Extended][extended]. It uses [librw][rw] for rendering and [Cowboy-69’s re3 port][loader] of [LINK/2012’s Mod Loader][ml].

**Open Beta 1.0** is the bundled modpack. It combines work from [FulGerNet’s Beta III][fulger], GTA3D’s *Back to the Streets* and other [community projects](CREDITS.md) with our own mission scripts, map edits, character work and engine changes. We used pre-release screenshots, trailers and show-floor recordings as references. The result is a fan reconstruction spanning several stages of development. Some details, including the demo route and Darkel’s jobs, are our interpretations.

[What changed from retail](#what-changed-from-retail) · [Installation](#installation) · [Controls](#controls-and-saves) · [Build from source](docs/BUILDING.md) · [Credits and special thanks](CREDITS.md)

> **Private preview** · You need your own classic PC copy of GTA III. The Windows player package contains the shortcuts. GitHub’s source download contains the engine project and build tools. The complete modpack is still under review for redistribution.

## Three ways to play

| Windows shortcut | Where you start | What loads |
| --- | --- | --- |
| **Race'n'Chase (GTA III)** | Classic campaign menu | Your original game data on Race'n'Chase, with the mod list empty. |
| **Open Beta – Demo** | Outside Luigi’s at 10 PM | A single E3-style delivery mission with its own startup, HUD and pause screen. |
| **Open Beta – Story** | Campaign menu | The original story with the shared Beta world, revised missions and optional side jobs. |

For a quick comparison, start the original campaign, then try the opening again in Story. Look at Claude and 8-Ball, the getaway car and the streets on the way to Luigi’s. Each shortcut has its own saves.

## What changed from retail

### Missions and gameplay

- **E3 Demo** starts directly on the pavement outside Luigi’s. Head to Trenton, pick up a Stallion and park it in the first safehouse garage. The marker changes if you leave the car, and a ten-minute recovery timer starts. The [mission source](tools/editions/iii_beta_mission.py) separates the recorded starting point from the route we wrote.
- **Story Mission Revisions** changes the opening getaway from a Kuruma to a Sentinel. Three Luigi mission sections use revised scripting, including a different dockside camera, character placement and a pink Perennial in place of the Stallion. Other changes adjust mission heights around Liberty Campus, add Donald Love’s silent butler to a rooftop scene and give Marty Chonks a daytime payphone marker.
- **Darkel Missions** adds two playable reconstructions. *Cold Reception* uses an ice-cream van. *Business Is Bad* gives you a rocket launcher and one minute to take out 20 targets. The jobs unlock the Magnum and Minigun respectively, with refills at Darkel’s tunnel. The performances, dialogue and rewards were made for this project.
- **Beta Paramedic** replaces the retail side job with *Crazy Ambulance*. Stay within dispatch range of the hospital and work through 15 levels. Checkpoints at levels 5 and 10 add health and adrenaline at your hideouts. Finish level 15 for unlimited sprint.
- **Scene Skip** speeds through eligible scripted conversations and camera sequences while the mission continues to run. **Beta Credits** changes the ending audio mix and credits.
- **Manual Reload** lets you reload supported weapons before the magazine is empty. **Character Animations** changes gang sprinting and the one-handed weapon pose. **Street Musicians** adds performers to the city. The optional **Trainer** includes a Bedford Avenue destination.

### Liberty City

**City & Roads** controls 39 components together. It remembers selected variants, so switching the city off and back on preserves your choices.

- **Portland** gets a new mix of early street layouts, buildings, shopfronts and lighting. Look for Harwood’s pumps, the Saint Mark’s terraces, the Red Light District and Hepburn Heights blocks, the Portland View hospital, Chinatown’s brick corner and market, Ammu-Nation and the Frozen Food Produce sign. The Trenton building and its distant model retain the retail architecture, with local trees preserved.
- **Staunton Island** changes the Bedford Point road network, shop row, divided avenue and trees. Liberty Campus gets revised ground levels, courtyard, materials and roofs. Other work covers Liberty Memorial Coliseum, the waterfront, the mask sculpture, Torrington police headquarters and canal, and the Oicho-Kabu Casino exterior, lighting and collision.
- **Shoreside Vale and transit** change airport scenery, the elevated railway, train finish and subway artwork. Street props, newspapers, trees and district lighting tie the map changes together.

### Cars, public transport and emergency vehicles

- **Beta Vehicles** includes the Ariant, Hachura, Space, pickup, Transit, Humvee, Dyablo variants, Diablo Infernus, Alpha Taxi, Checker Cabbie, yellow taxi sign, school bus, Felly Tours coach, Securicar, patrol car, blue Enforcer, ambulance, fire truck and early helicopter. Several replace existing slots or offer alternate looks for the same vehicle.
- **Vehicle details** include new paint combinations, darker wheels, sport rims and longer RC antennas. The school bus has visible occupants and uses its single stair door in Story. The fire truck has a moving nozzle and a revised water jet.
- **Beta Vehicle Handling** changes driving characteristics independently of **Vehicle Finish**, which groups paint, reflections, tinted glass and vehicle lighting. The square-bodied Humvee and its olive colour are an interpretation of early footage.

### Claude, the cast and pedestrians

- **Beta Claude** starts with the jacket model. Choose **Claude (Alex)** for Alex Moreau’s version. Story also offers **Beta 1–5**, **Late Beta** and custom skins in Player Setup. The outfit rules cover the opening, prison and cutscene appearances.
- **Beta Cast** includes Luigi, Maria, Donald Love, the trailer robber, Catalina’s black and TV outfits, 8-Ball’s early face and plain prison clothes, and optional Alpha Misty. Story can use Joey’s ordinary outfit in his second slot. Alpha Misty starts off.
- **Pedestrians** combines the GTA3D selection with early Mafia, Colombian, Diablo and Zaibatsu appearances, the patrol officer, firefighter, FBI agents and pink-jacket pedestrian.

### HUD, maps and menus

- **Beta HUD** changes the counters, district names, objective colours and result messages. Vehicle names disappear. Mission Passed appears in green, while Mission Failed, Busted and Wasted appear in red with gold shadows. Captions sit above the result.
- **Basic Fonts**, **Beta Menu Colours** and **Interface Artwork** cover lettering, menu colours, mission portraits, weapon icons and the pager. **Pager Help Messages** uses the pager for tips without interrupting queued messages.
- **Radar** includes orange and blue map artwork with a grey rim. **Blinking Blips** makes objective triangles and squares flash every 600 ms and removes their black outline.
- **Loading Screens and Menus** includes the E3 logo, startup, simplified Demo pause screen and loading art, plus blue loading screens in Story.

### Weather, graphics and sound

- **Beta Timecycle** changes the sky, fog and lighting through the day. **World Appearance** covers water, weather and particles. **E3 Color Filter**, **E3 Ambient Occlusion**, **E3 Lit Tiles** and **E3 Light Glows** have separate controls. Glows enlarge the halos around lights, signals and billboards.
- **No Camera Shake** removes impact and explosion shake and its extra blur. **No Light Streaks** starts off, so trails remain visible. For depth-based ambient occlusion, turn MSAA off and use hardware with depth-texture support.
- **Radio and Dialogue** includes alternative Head Radio and Lips 106 mixes, the PS2 police scanner and, in Story, Asuka and Catalina dialogue from the PS2 version. **Sound Effects** includes Beta and teaser-based sounds and retains the retail carjacking voice.
- **FusionFix for re3** adapts timing, visibility, water rendering, widescreen framing, display modes and input fixes. It draws on [GTA III FusionFix][fusion]. Race'n'Chase also integrates profile handling, streaming updates and in-game mod switching into the engine.

[All 133 components by menu entry](docs/COMPONENTS.md) · [Switch behaviour in both profiles](release/switches.csv) · [Test coverage](docs/QA.md)

## Installation

1. Extract the entire Windows ZIP into a new writable folder such as **C:\Games\RNC**. Keep the shortcuts beside the runtime folder.
2. Open one of the three shortcuts and select the root of your **classic GTA III PC** installation when asked. Use a clean copy if you want to compare against retail. The Definitive Edition uses different data.
3. Allow the first setup to finish. Later launches check the originals and reuse prepared files. Close one session before starting another.

The Windows build uses Direct3D 9, OpenAL and .NET Framework. All three shortcuts target the same engine. The base shortcut skips mod discovery. Any replacements already installed in your original data will still be present.

## Controls and saves

| Control | Action |
| --- | --- |
| **Options → Mod Loader → Modifications** | Change Open Beta features during play. |
| **Esc** / **Shift + Esc** in Demo | Pause or resume / open the full menu. |
| **R** | Reload a supported weapon with Manual Reload enabled. |
| **Space**, **Enter**, left click or controller **Cross** | Skip an eligible scripted Story scene. |
| **Alt + Z** | Open the bundled trainer when enabled. |
| **Player Setup** | Select Claude’s appearance. |

Demo and Story share [the Beta preset](profiles/Beta.ini). They remember Manual Reload separately. The base game has its own clean profile. Keep saves with the mode that created them.

**Save before changing the E3 Demo Mission switch.** The one-mission script and the regular campaign use different mission tables. Confirm New Game to change scripts, or toggle back to cancel. No relaunch is needed. A running mission may finish its current script, loaded vehicles and pedestrians can keep their models until they stream out, and traffic paths update when the world loads. Story loading artwork changes on the next splash.

## Source and credits

The [build guide](docs/BUILDING.md) walks through compiling the engine, generating missions and testing the profiles. Start with [native code](src), [profile and rendering code](tools/collection), [mission scripts](tools/editions), [mod definitions](modloader) or [tests](tests). The [release records](release) identify the exact 1.0 player and payload.

Special thanks to **Norbi (restoredguy)**, **Alex Moreau** and **RomanianDavid**, to the re3 and GTA3D teams, and to **FulGer** for making earlier work available. See [contributors, project links and special thanks](CREDITS.md) and [full credits and notices](docs/credits.txt). The [license](LICENSE) covers the original work specified there. Other code, artwork, recordings and game content retain their own terms.

[hez]: https://github.com/Hezkore/hez-gta-re3
[extended]: https://github.com/x87/gta-extended-2025
[rw]: https://github.com/aap/librw
[loader]: https://github.com/Cowboy-69/modloader
[ml]: https://github.com/thelink2012/modloader
[fulger]: https://github.com/FulGerNet/III-beta/tree/v0.2.0
[fusion]: https://github.com/ThirteenAG/WidescreenFixesPack/tree/35ba25ecf47c81332fdbd2c60e3facf5a7cb2c08/source/GTA3.FusionFix
