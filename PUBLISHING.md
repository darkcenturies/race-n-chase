# Release checklist

**The December 23 standalone package is on hold after a [Defender quarantine](docs/QA.md#standalone-build-on-hold). Do not install or distribute it.**

Build privately from verified main. The owner controls publication. Keep the GitHub repository private and the ZIP a review candidate until explicitly cleared.

Only the player target is eligible for publication. Check its SHA-256 against
the player entry in `build-info.json`. Test the extracted player itself with
ordinary launch and save controls before release. QA reports cover a separate
executable and cannot sign off gameplay for the player.

**Required startup checks** — Run the [startup check](docs/QA.md#startup-gate) on every shipped profile. Require interactive menus and successful gameplay. Retain all launch timings for comparison. The owner accepts the current startup times. Neither the one-second target nor the FulGer median blocks release.

1. Prepare the engine in a clean checkout using [the build guide](docs/BUILDING.md). Check the original [upstream links and special thanks](CREDITS.md), per-component authors, notices, license terms and source obligations. Track each third-party file as cleared, locally reconstructed, separately obtained or excluded. Resolve missing authors and private-only assets before distribution. Review the full Git history before any visibility change.
2. Keep unchanged GTA III game data external. Verify any local reconstruction against a supported clean installation. Check the ZIP for personal state, other editions, developer binaries, original archives and machine-specific paths. The current [lock](release/source-lock.json) describes the two-profile input. A new player needs a fresh review and lock. Record any local security hold in **%LOCALAPPDATA%/Race-n-Chase/held-players.txt**, one player SHA-256 per line. Keep local evidence private. A clean on-demand scan cannot clear a real-time detection. Stop all candidate launches and distribution on detection and require security review before a new candidate.
3. Check free space, stage the player through the Microsoft Defender gate and record SHA-256 for the player, archive and per-file release manifest. Check every CRC and resolve both extracted Beta shortcuts. Check direct re3.exe launch, a named preset and direct launch again. Launch against a separate owner-supplied classic PC installation. Check original content, empty mod selection and isolated saves in the base game. Exercise both directions of every Demo and Story menu switch. Report skipped tests, pending paths and historical review separately.
4. For a future approved release, tag the tested source on main. Attach one full player ZIP, the updater and any verified [patch archives](docs/PATCHES.md) to GitHub Releases. Verify each supported upgrade against its original release and compare the resulting installation to the full target inventory. Keep the checksum files and full manifest with local build evidence. Include the embedded manifest SHA-256 in the release notes as described in the build guide. Include the installation guide, linked upstream projects, special thanks, license notices, applicable corresponding source, known limitations and the exact manifest inside the ZIP. A source-only release must state which game and community inputs the user supplies. GitHub’s automatically generated source archive does not include the compiled game.

## Current distribution limits

The engine builds from public source inputs. The complete playable package still depends on a reviewed private payload. The [credits](docs/credits.txt) identify private-use material and unconfirmed contributors, including character models and recordings. Confirm redistribution terms for each pack, replacement, library, trainer and recording or provide a local importer or omit it. Keep the original Collection private. Repository preparation does not approve any public upload.
