# Credits and special thanks

**Race'n'Chase** is led by **techvalkyrie** (darkcenturies). Our work includes the engine integration, paired mod profiles, E3 mission reconstruction, campaign changes, interface, conversions, testing and packaging. Open Beta builds on years of work by other developers, artists, archivists and players.

## Engine foundations

The [CLEO team](https://github.com/cleolibrary/CLEO-Redux/releases/tag/1.6.0) supplies CLEO Redux 1.6.0 for re3 x64. See the [installation guide](https://re.cleo.li/docs/en/installation.html) and the bundled license.
The [Sanny Builder Library](https://github.com/sannybuilder/library/tree/871aaf55ce3fe2cdaa8ed25029270bdefe5186e4) supplies the GTA III and x64 command definitions. The local re3 copy removes an unsupported retail version tag from 13 commands.

| Project | Contribution |
| --- | --- |
| [Hezkore’s hez-gta-re3](https://github.com/Hezkore/hez-gta-re3/tree/4b9007403805304b0c8eeb1f87a40b46ac99b9eb) | Direct3D 9 engine base. Thanks to Hezkore and the re3 team, including aap, erorcun, Fire_Head, Nick007J and Serge. |
| [x87’s GTA Extended](https://github.com/x87/gta-extended-2025/tree/f8142f1a7cefcfd6bcd778ed8802e21c93b97c91) | Extended engine branch, combined with Hezkore’s branch using the [shared ancestor](https://github.com/Hezkore/hez-gta-re3/tree/3233ffe1c4b99e8efb4c41c6794b4fce880cf503). Thanks to Cowboy69 for the Liberty Extended gameplay, camera, audio, input and photo mode work. |
| [aap’s librw](https://github.com/aap/librw/tree/5501c4fdc7425ff926be59369a13593bb6c81b54) and [Hezkore’s librw](https://github.com/Hezkore/librw/tree/e5e485b345b34557d5a4ae6020eaf848503edea4) | Rendering and the Direct3D backend. |
| [LINK/2012’s Mod Loader](https://github.com/thelink2012/modloader) and [Cowboy-69’s port](https://github.com/Cowboy-69/modloader/tree/76c127e983069bcb1308b198c11ce8b81147b0bc) | Loader, plugins and the foundation for the in-game menu. |
| [GTA III FusionFix](https://github.com/ThirteenAG/WidescreenFixesPack/tree/35ba25ecf47c81332fdbd2c60e3facf5a7cb2c08/source/GTA3.FusionFix) | ThirteenAG and contributors’ fixes informed the native re3 adaptation. |
| [gta-reversed contributors](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Weather.cpp) | San Andreas weather and wind interpolation, plus the [heat haze reference](https://github.com/gta-reversed/gta-reversed-modern/blob/master/source/game_sa/PostEffects.cpp) for local fire distortion. |
| [aap’s PortableGTA](https://www.mixmods.com.br/2021/06/iii-vc-sa-portablegta-change-saves-folder-mudar-pasta-user-files/) | Reference for keeping player files beside the executable. Each game mode has its own save folder. |
| [OpenAL Soft](https://github.com/kcat/openal-soft), [mpg123](https://www.mpg123.de/) and [Microsoft’s .NET hosting interfaces](https://github.com/dotnet/runtime/tree/v8.0.0/src/coreclr/pal/prebuilt/inc) | Audio playback, decoding and the managed profile host. |

The private [Race'n'Chase Collection](https://github.com/darkcenturies/race-n-chase-collection/tree/979c4bb5a9087632580b8af40d0e903d92be00c3) is the source of this integration. The [GTA Workshop mapping work](https://github.com/darkcenturies/gta-workshop/pull/204) documents our measurement and comparison methods.

## Open Beta team

- **Norbi (restoredguy)** worked on Portland, northern Staunton, zones, water, distant scenery and garage placement.
- **Alex Moreau (AlexMoreau888)** contributed Beta Claude, the blue radar, Ammu-Nation frontage, E3 research, southwest Staunton streets and culling work.
- **RomanianDavid (rebeldavid / rebeldavid2010)** contributed Beta Recreations, early Maria and Luigi, heads and hair, the trailer robber, Claude variants and props.

## Community contributions

- **Mr. Jago and the GTA3D team** created [*Back to the Streets*, Public Build 1 (2019)](https://www.moddb.com/mods/grand-theft-auto-3d/downloads/build-1-back-to-the-streets). Open Beta uses their Portland scenery and pedestrian models. Thanks to The Hero, Fire_Head, Kalvin, guard3, DimZet, Derrick Keno, Dwaine013, Jinx, Son Of Big Boss and the rest of the team for world, code, texture, pedestrian, vehicle and scripting work. Thanks also to the GTA3 Alpha Version and Alpha Edition teams.
- **Filip454 (Filipcreate)** contributed weather, water, particle, handling and sound work. **GrimRipper** created the 2010 Beta Player Model. Some supplied character models still have uncertain authorship. Their inclusion does not establish a date or creator.
- **VillageIdiot (ViIIageldiot)** created *GTA 3 Audio Restoration*, including the PS2 police scanner and Asuka and Catalina lines. **Pedro Alvarez (Pedro1601)** created *GTA 3 Beta Radios Lite*. Thanks to ITRAVIC and ZomBear for radio edits. The new Darkel lines use Qwen3-TTS. Bill Fiore’s original game credit is separate from these new recordings.
- **FulGerNet (FulGer)** selected and packaged GTA3D pedestrians for [Beta III v0.2.0](https://github.com/FulGerNet/III-beta/releases/tag/v0.2.0). See [Beta III’s contributor credits](https://github.com/FulGerNet/III-beta/blob/v0.2.0/CREDITS.md).

## Standalone additions

Thanks to **Izzy** for [Lively Vehicle Physics for GTA San Andreas](https://www.nexusmods.com/gtasanandreas/mods/3195). Its starter behavior and breakable windows inspired [Vehicle Dynamics](docs/VEHICLE-DYNAMICS.md). The RnC implementation uses the integrated engine and ships no San Andreas plugin or assets.

The combat, movement, lighting, vehicle and prop changes come from [our Collection integration](https://github.com/darkcenturies/race-n-chase-collection/tree/3c7a9792f67939570727e1d81ccf19ae400cb992/tools/collection). The private package uses Alpha weapon geometry and Uzi artwork, Canopy Shadows, Cartel Summer D, Petrol Advertising and the reconstructed magazine title. See the [asset register](mods/open_beta/additions.json). Original creators retain their rights. Individual authorship and redistribution terms for the private inputs still need confirmation.

## Windows icon

The [Claude icon](src/platform/race-n-chase.ico) adapts the project owner’s supplied GTA III artwork. The close-up was created with OpenAI image editing using the re3 icon as the framing reference. Original artwork rights remain with their respective holders.

## Special thanks

Thanks to **DMA Design and Rockstar Games** and the original GTA III artists, engineers, writers, actors, musicians and testers who made Liberty City. Thanks to **GameReactor** and **PSX Nation** for the E3 recordings, and to everyone who preserved footage, compared screenshots, identified buildings and tested reconstructions. The [teaser](https://www.youtube.com/watch?v=ygdtkkCFxkE) and [sound reference](https://youtu.be/UlBsw1huQtM) helped guide presentation and effects.

[Read the complete contributor roll, component notes and license texts](docs/credits.txt). This preserves the credits shipped with the 1.0 pair, including shared Collection acknowledgements. A few historical notes refer to older defaults. The current [player guide](README.md) describes the active preset. Please report missing or incorrect attribution with a source and the affected component.
