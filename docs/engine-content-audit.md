# Which changes should require a new player?

An author moving a package, choosing a paint colour or editing a credit should
be able to ship the changed mod alone. A new game format, a new simulation
operation or a change to save compatibility still warrants a player review.

## Data deployed with the player

The authoring files in [data](../mods/open_beta/data/) ship under
`engine/profiles`. Restart the player after changing a table. Active mod
and resource checks still apply. The files are read once per process.

| Table | Content |
|---|---|
| vehicles | Mesh signatures, paint, vehicle features, boarding and radio aliases |
| rewards | Job grants, refill sites and pager notices |
| missions | Mission fingerprints, progression guards, scene cues, actor setup, face animation, credits track and choices |
| scripts | Supported script layouts, live overlays, campaign scripts and save suffixes |
| loading | Startup messages, font bank, screen selection, exclusions, source files and sequence rules |
| outfits | Character catalogs, player assets, skin labels, scene assignments and priorities |
| weapons | Inventory bindings, icon framing, pickups, prices, animations, attachment transforms, sound cues and effects |
| groups | Menu labels, membership, alternatives, linked selections and live reload operations |
| world | Placement provider, orphaned distant meshes, horn donors, industrial effects, vegetation, signs, windows and lighting |
| interface | Corner logo layout and driving prompt keys |
| launcher | Edition registrations, shortcut destinations, first-run providers, linked model sets and recovery settings |
| features | Component owners, tyre damage policy, session choices and follow camera tuning |
| resources | Native module owners, approved feature permissions, mount rules, table scopes, reload operations, textures and dependencies |
| radio | Station metadata, unlocks, vehicle presets, artwork, layout, cut broadcasts and optional audio probes |
| room | Optional interior location, performers, guests, voice cues, lights and beat grid |

## Session behavior and file formats

The launcher resolves session roles and approved providers in `resources.tsv`.
A role can select several independent behaviors in `features.tsv`. Repeated
`session` rows for the same behavior allow any listed source. The running
script supplies the demo state during a deferred switch. The linked profile
remains independent of that switch. Missing behavior rows leave overrides off.

Keep binary field widths, archive and save bounds, trusted original checksums,
and native stream identifiers in the format adapters. Packs select the actual
tracks, mission layouts, visible captions and compatible presentation assets.
A catalog cannot authorize another executable or approve its own original files.

Street performance, cart and HUD art sources live under
`mods/open_beta/native`. Their native plugins still require recompilation
for source edits. Old duplicate includes have been removed. The historical
review below describes an earlier revision.

The launcher registers GTA 2000 as a modpack on the re3 host. Its mounted
world provides the campaign, native modules and settings. Only the installed
catalog can grant a manifest access to a native operation. Each permission
binds the provider, operation, scope and supported engines. The host checks
identifiers, paths, duplicates and campaign ownership. A manifest cannot
grant itself a permission. Preserve registration order and saved folder names
when editing the catalog.

The launcher reads its own defaults before starting the player. A missing
launcher table leaves saved choices available and omits first-run selections. A missing resource policy disables loose live
changes. Deploy the tables and their readers together. A mod can select a
reload operation, but the adapter controls writable paths. Native stream
limits, save layouts, path checks and resource lifetime remain code.

The linked menu has two layers. The presentation file `menu.tsv` orders
the visible categories. The profile table `groups.tsv` maps each selection
to installed providers and defines which variants exclude one another.
The appearance and weapon tables assign assets to stable slots. Preserve
saved keys, slot numbers and file format checks when changing those assets.
Mission scripts own objectives. The interpreter still validates the layout
before applying any scripted redirect.

The active readers and their data must ship together. This migration has
not been built, tested or deployed. The historical review below also covers
older tools and diagnostic fixtures outside the runtime migration.

## What was checked

This is a source review of [05bcb5e](https://github.com/darkcenturies/race-n-chase/commit/05bcb5e23f3f8739ddb8deaef8649719b351ae27),
before the City & Roads location changes. The paths below refer to that
revision. This is a migration plan. It does not certify any installed build.

The scan covered every tracked text file under `src/`, including added lines
in upstream patches. The review followed selected matches through staging
lists, the Open Beta launcher, component switches, live reloads and save
handling. The counts measure where to look. They include tests, comments,
interfaces and module code. A feature name alone does not establish a defect.
An unlabelled coordinate or material can also escape a name search.

| Area | Text files | Files with a profile or feature marker |
|---|---:|---:|
| Engine | 181 | 105 |
| Gameplay | 44 | 35 |
| Mod Loader | 188 | 37 |
| Platform | 6 | 4 |
| Renderer | 19 | 14 |
| Rendering helpers | 1 | 0 |
| Experimental multi-game host | 14 | 2 |
| **Total** | **453** | **197** |

To reproduce the counts, read `git archive 05bcb5e src` as a tar stream,
skip directories and files containing a NUL byte, and search each remaining
file once with the following case-sensitive Python regular expression. For
`.patch` files search only lines beginning with `+`, excluding `+++`.

```text
\bBeta[A-Z]|\b(?:beta-|e3-|pack-beta-|GTA_COLLECTION_|g2k-|valkyrie-|Gta2k|GTA2K|Alpha[A-Z]|Campaign[A-Z])
```

## First migration in source

* **City & Roads.** `mods/open_beta/locations.dat` describes the three
  pickups, both jump routes and the hospital's parked ambulance, mission
  ambulance and medic. `MapLocations.h` reads the rules, `MapSpawns.h`
  restores the saved generator transform after processing, and
  `Gta3Stunts.h` limits edits to two supported III stunt layouts.
  Adding a different script format still needs adapter support.
* **Menu.** The launcher selects `engine/profiles/open-beta-menu.tsv` for
  Open Beta and Demo. The file supplies ordered sections, display names,
  status wording and independent entries. Missing or invalid data leaves
  the original flat menu. Edit `mods/open_beta/menu.tsv` in source.
* **Beta Credits.** The heading and names come from `Beta Credits/team.txt`.
  This leaves formatting and scroll timing with the renderer.
  The speech edit and backing track timing in `BetaEndingVoice` in
  `src/platform/upstream.patch` need a separate audio review.

Keep a save from each published location version. When moving a pickup again,
append its old destination to the same row. The reader accepts multiple prior
positions and rejects a position claimed by more than one pickup.
Verify that switching districts restores the correct script from a pristine
source. Applying a patch guarded by the original script fingerprint to an
already patched buffer cannot establish that the switch succeeded.

## Migration order

### 1. Bind map and vehicle changes to the content actually in use

| Finding at the audited revision | Owner and first acceptance check |
|---|---|
| `src/engine/integration/BetaLocations.h` embeds three pickup pairs, two jump routes and district IDs. `src/gameplay/upstream.patch` calls the pickup rule during updates. `BetaLiveScript.inc` applies stunt changes to running and staged scripts. | **City & Roads** supplies positions, routes and activation conditions. The III player validates the script layout and owns checkpoint writes. Load an old save, change the district twice, collect a package and reload. Confirm exactly one pickup and one award. Check both jump flags independently. |
| `src/gameplay/BetaHospital.h` embeds the hospital generator, vehicle and medic positions, heading and mission match. | **Portland** supplies the placements. Keep generator lifetime in the player. Check an occupied slot, an unrelated mission and a save made after a spawn. The generator's original position and heading must survive. |
| `src/engine/integration/BetaSchoolBus.inc` checks the bus ID and Story mode. `src/gameplay/upstream.patch` separately increases passenger capacity and handles the step animations. `src/renderer/upstream.patch` changes glass opacity for a matching bus colour. | **The winning bus model** should supply stair position, seat layout and material settings. A stock or custom bus can share the model ID. Check both with the vehicle pack off and with a higher-priority replacement. Check boarding, exits and glass on the intended bus. This is a risk identified in code, not a confirmed gameplay failure. |
| `src/engine/CollectionBetaVegetation.inc` includes the IPL list, casino exclusion rectangle, shadow exceptions and plant texture matches. `CollectionPortlandProps.inc` names two placement files. | **The district** supplies scene membership, exclusions and model/material matches. Keep entity ownership and streaming in `BetaLivePlacement.inc`. Reload with missing files and verify rollback. Check both sides of the casino curb, LODs, shadows, paths and ground collision. |
| `src/gameplay/SevenRoom.cpp` ties the room and speaker to exact world positions. `src/gameplay/modules/BuskerModule.cpp` defines a fixed performance site and arrival offsets. | **The room and performance mods** supply their own sites. Keep ground, clearance, actor ownership and sound handle checks. Walk away, return, disable the mod and let a mission take over the same actor or speaker. |

### 2. Let content changes ship independently

The following vehicle checks need a stock, modded and higher-priority custom
model comparison. In `src/gameplay/upstream.patch`, the fire truck nozzle
offsets and tank rotation use different conditions. Confirm the tank frame
exists before using its offsets. The Esperanto front lift checks
`LinkedBeta()`. The standalone launcher also sets that flag for Retail.
Confirm the intended handling provider before applying a special lift.
These are source findings. Neither has been reproduced in play here.

| Finding at the audited revision | Owner and first acceptance check |
|---|---|
| `mods/open_beta/OpenBetaPacks.inc` already lives with the mod, but `src/engine/CollectionModMenu.cpp` compiles the groups, labels and special entries into the player. `mods/open_beta/CollectionModProfile.cs` also groups child components. | **The profile** publishes ordered display metadata alongside the resolved component list. Keep search, scrolling, dependency checks and stable IDs in the player. Change a single label with an unchanged executable. Verify existing priorities, custom entries and the independent Retail menu. |
| `src/renderer/upstream.patch` embeds a team heading and five names in `BetaCredits::Team`. `src/engine/integration/BetaHudGlyphs.h` embeds glyph pixels. `CollectionE3Logo.inc` loads a mod texture but sets its own bounds. | **Credits and HUD mods** supply bounded credit rows, glyphs and placement. Keep text measurement, clipping and pager overlap handling in the renderer. Test missing artwork, long names, a mid-roll toggle, 4:3 and widescreen. |
| `src/engine/integration/BetaPagerHelp.inc` already reads wording from `pagerhelp.dat`, but lists the game text keys requiring a driving prompt. `src/gameplay/AppearancePolicy.inc` maps specific skin aliases to assets. | **The relevant language or character pack** supplies exceptions and aliases. Resolve current bindings at display time. Check translated and custom strings, rebound controls, an absent texture and a saved skin name. |
| `src/renderer/CollectionBetaFleet.inc` identifies car panels by model and colour. `src/engine/integration/BetaPlates.inc` embeds atlas names and UV tiles. `BetaSpace.inc` and `BetaYakuza.inc` recognize specific paint and trim. | **Each vehicle variant** supplies its material mapping. Keep geometry validation and rendering code in the player. Verify regular, damaged and distant parts. A different mesh in the same slot must reject the old mapping. Use the existing settings pattern in `CollectionVehicleWhips.inc` for tunable values. |
| `src/engine/integration/BetaStands.inc` constructs a cart in code. `BetaMagazine.inc` conditionally embeds title pixels when its include is available. | **The prop mods** should prepare the mesh and texture at asset-build time where possible. Retain the source checks before applying a replacement. Check a custom prop with the same name and compare geometry, transparency and collision. |
| `src/engine/shared/PixelSignMaterials.h`, `FacadeWindowLayouts.h` and `src/engine/integration/CollectionFixtureLights.inc` bind specific textures, models, window grids and lamp directions. `src/engine/EnvironmentHost.cpp` also supplies a district reflection preset. | **The map or lighting pack** supplies the lookup tables and preset. Keep shader execution and visibility tests in the renderer. Compare daylight, night, rain and damaged lights with a second map that reuses a model number. |
| `src/engine/integration/BetaLiveAudio.inc` maps five stream slots to filenames. `src/engine/shared/CampaignRadioDial.h` and `src/modloader/services/RadioHost.cpp` contain parallel station lists. `src/platform/upstream.patch` contains station fallbacks and credits audio timing. | **Audio packs** supply station order, names, file mappings and cue metadata. Keep decoding, slot bounds and saved radio bytes in the title player. Test a missing station, an open decoder during a toggle, a saved car and radio off. |

### 3. Separate mission authorship from script execution

* **Darkel.** `src/engine/integration/BetaDarkelRewards.inc` contains job
  assignments, item quantities, refill sites and English notices.
  `src/gameplay/MissionPolicy.inc` supplies destinations and spawn choices.
  Move these to the mission pack. The III player should still own pickup
  handles, replay suppression, completion bits and duplicate checks. Test
  first clear, repeat clear, death, a full pickup pool and save reload.
* **Finale.** `src/engine/integration/BetaDamScene.inc`, `BetaDamMotion.inc`
  and `BetaDamDialogue.inc` contain scene direction and dialogue edits.
  The scene pack can own cues, camera paths and text. Keep the script
  fingerprint, instruction boundaries and return paths in `BetaDamMission.inc`.
  Test both choices, skip, cancellation and an unfamiliar mission script.
* **Progress and live switching.** The Darkel duplicate-progress correction
  in `src/gameplay/upstream.patch` reads known script instructions and globals.
  `src/engine/integration/BetaLiveScript.inc` checks Story and Demo layouts
  before a live change. Keep those checks in the III adapter. A data file
  must never specify a memory address, arbitrary script write or jump target.
  Check pending profile switches while a mission is active and confirm
  progress advances exactly once.

## Boundaries for future changes

* The [multi-game host](Unified.md) owns discovery, game identity, plugin
  compatibility and per-game directories. Its frame callback is insufficient
  for pickup ownership or script mutation. Keep those operations in the
  matching game player. Check unsupported game IDs in
  `src/unified/mods/PluginHost.cpp` before invoking a plugin.
* Use the resolved profile and the actual winning asset to select data.
  Read a bounded set of typed records on load or profile change. Validate
  the entire replacement before publishing it. Reject conflicting records,
  invalid numbers and out-of-range references. Clear stale state on shutdown.
  Keep file reads and parsing out of the per-frame loop.
* Preserve serialization checks in `src/engine/integration/CollectionSave.inc`
  and `CollectionSaveTail.inc`, model streaming in `BetaLiveStreams.inc`
  and dependency handling in `src/modloader/services/CollectionProfile.h`.
  Source filenames and prefixes are insufficient evidence of exclusive use.
  Check `sources.txt` and the build target before moving a module.
* For each extraction, change one content value with the same player binary.
  Verify the update includes the data, resolves the new value and restores
  the original behaviour when disabled. Run the same case in a clean Retail
  profile, Open Beta, Demo and a profile reusing the underlying resource.
  Confirm each mod's intended scope and preserve user priorities.

Start with `tests/test_open_beta_packs.py`, `tests/test_live_registration.py`,
`tests/test_open_beta_live.py`, `tests/test_beta_locations.py`,
`tests/PortlandParking.cpp`, `tests/test_darkel_pickups.py`,
`tests/test_beta_dam_mission.py`, `tests/test_portable_saves.py` and
`tests/test_changed_files.py`. Extend them for the cases above. Record the
actual player, renderer, profile, loaded data and on-screen result separately
from source checks.
