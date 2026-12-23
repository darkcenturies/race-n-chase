# Release checklist

**The December 23 standalone package is on hold after a [Defender quarantine](docs/QA.md#standalone-build-on-hold). Do not install or distribute it.**

Build privately from verified main. The owner controls publication. Keep the GitHub repository private and the ZIP a review candidate until explicitly cleared.

1. Prepare the engine in a clean checkout using [the build guide](docs/BUILDING.md). Check the original [upstream links and special thanks](CREDITS.md), per-component authors, notices, license terms and source obligations. Track each third-party file as cleared, locally reconstructed, separately obtained or excluded. Resolve missing authors and private-only assets before distribution. Review the full Git history before any visibility change.
2. Keep unchanged GTA III game data external. Verify any local reconstruction against a supported clean installation. Check the ZIP for personal state, other editions, developer binaries, original archives and machine-specific paths. The current [lock](release/source-lock.json) describes the two-profile input. A new player needs a fresh review and lock.
3. Check free space, stage the player through the Microsoft Defender gate and record SHA-256 for the player, archive and per-file release manifest. Check every CRC and resolve the three extracted Windows shortcuts. Launch against a separate owner-supplied classic PC installation. Check original content, empty mod selection and isolated saves in the base game. Exercise both directions of every Demo and Story menu switch. Report skipped tests, pending paths and historical review separately.
4. For a future approved release, tag the tested source on main. Keep the player ZIP and SHA-256 sidecar in GitHub Releases. Include the installation guide, linked upstream projects, special thanks, license notices, applicable corresponding source, known limitations and the exact manifest. A source-only release must state which game and community inputs the user supplies. GitHub’s automatically generated source archive does not include the compiled game.

## Current distribution limits

The engine builds from public source inputs. The complete playable package still depends on a reviewed private payload. The [credits](docs/credits.txt) identify private-use material and unconfirmed contributors, including character models and recordings. Confirm redistribution terms for each pack, replacement, library, trainer and recording or provide a local importer or omit it. Keep the original Collection private. Repository preparation does not approve any public upload.
