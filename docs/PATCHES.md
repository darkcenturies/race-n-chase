# Open Beta patch archives

The Windows updater can download a smaller ZIP when an installed release matches
the source of a published patch. Players with the 1.0 or 1.0-R2 updater
need the new updater executable once to use patch downloads. Keep one complete
player ZIP in each release for fresh installs, older updaters and fallback.
Players should never extract a patch over a game manually. A patch can retire
files and includes clean settings templates for the updater to merge.

## Release numbers

Follow the [SA-MP client release pattern](https://github.com/Struptos/sa-mp-archive/tree/ebdc9a94467a51fce69fdd285cf26af9b858b457).
The original Open Beta package is the base release, `1.0`. Its first compatible
public update is `1.0-R2`, followed by `1.0-R3`. Count published player packages,
not commits, build attempts or updates to the source layout. Choose a new base
for a new release line. Its first public build again has no suffix. Keep test
candidates out of the public patch chain.

## Build a patch

For 1.0-R3 use the verified, archived 1.0-R2 ZIP as input. Run
`python -B -m mods.open_beta.public_scope R2_ZIP NEW_STAGING_FOLDER` to
stage the corrected inventory. It refuses any other base. Verify the player
and scan the staging folder and full ZIP before making the two direct patches.
The original 1.0 and R2 downloads have been withdrawn. Keep them offline.
The updater recognizes their two inventory digests only for direct patches
advertised by the selected stable release. It verifies the installed files
before removal and retires matching generated cache entries with rollback.

For the historical 1.0-R2 patch, extract the published 1.0 player ZIP to a clean staging directory.
Run `python -B -m mods.open_beta.chinatown STAGING --trainer PATH_TO_TRAINER_DLL`
with the reviewed R2 module before packaging. The staging tool checks the original
inventory and the Trainer digest before updating the layout. Omitting the Trainer
argument produces a map-only test fixture. Never publish that fixture as R2.

Start with the exact previous player ZIP and the complete new player ZIP from
the [candidate build](OPEN-BETA-BUILD.md). Verify both against their release or
build records. Use the player packages, never a QA build, a local installation
or the outer GitHub Actions artifact. Both ZIPs must contain `engine/manifest.json`.
Use an NTFS output directory outside the game and repository.

From the repository root, run the following PowerShell command with your paths.

```powershell
python -B -m mods.open_beta.patch `
  "D:\Releases\1.0\Race-n-Chase-Open-Beta-Win64.zip" `
  "D:\Releases\1.0-R2\Race-n-Chase-Open-Beta-Win64.zip" `
  "D:\Candidates\1.0-R2" `
  --from-version 1.0 --to-version 1.0-R2 `
  --notes "Fix the Chinatown wall and Trainer input on toggle."
```

The command creates `Patch-Race-n-Chase-1.0-1.0-R2.zip` locally. It verifies
both inventories and the actual bytes of every file, checks security holds,
and verifies and scans the patch with Microsoft Defender before finalizing it.
It refuses to overwrite an existing candidate.

The ZIP contains new and changed files at their normal paths, the complete
target inventory, clean copies of `race-n-chase.ini`, the Vehicle Dynamics
settings if present, and the shipped shortcuts. These small templates can
differ on a player's machine. Unchanged engine and mod binaries stay out.
The target inventory determines which shipped files are retired. The patch
uses the original target inventory bytes so its identity matches the full
player download.

## Prepare a release

1. Follow the [publication checklist](../PUBLISHING.md), including exact player
   acceptance and owner approval. Test the updater against a separate copy of
   the previous release. Verify both Beta profiles and Classic. Check the
   installed files against the target and verify that settings, custom mods
   and saves survived.
2. Keep the full ZIP and updater executable. Attach the patch ZIP alongside
   them if smaller than the full ZIP. Check the uploaded patch digest against
   the printed patch SHA-256. Keep its exact filename.
3. Keep the existing single `Manifest SHA-256:` line for the new player ZIP's
   embedded inventory. Append the generator's filename line and optional
   `Patch notes:` line verbatim to the GitHub release body. Start each at
   column one without list markers or Markdown formatting. Use a single short
   summary of up to 60 characters. The following illustrates the format.

```text
Manifest SHA-256: <target inventory SHA-256>
Patch-Race-n-Chase-1.0-1.0-R2.zip: <source inventory SHA-256> <target inventory SHA-256>
Patch notes: Fix the Chinatown wall and Trainer input on toggle.
```

Each inventory digest is the lowercase SHA-256 of the corresponding ZIP's
uncompressed `engine/manifest.json`. The external build manifest also lists
the inventory itself and has a different hash. Version labels are for display.
The updater matches eligible downloads by inventory digest. Keep previous
releases available to support chains of smaller patches. For a direct patch
from an older version, repeat the command using that original full ZIP and
the newest full ZIP, attach the additional patch and append its filename
line to the newest release.

Run the generator tests with
`python -B -m unittest discover -s tests -p test_patch.py`. These synthetic
tests simulate the scanner. The real packaging command requires Defender.

## Installation and recovery

The updater uses verified inventory digests to choose a chain of at most 32
patches cheaper than the full ZIP. If there is no suitable chain, it selects
the full ZIP before downloading. A failed digest check stops the update.
Local reconstruction needs temporary space for a complete ZIP and a staged
installation. The displayed size is the network transfer only.

The installer checks the staged folder with Defender, moves affected files
to temporary rollback storage and verifies the installed inventory before
discarding the originals. An ordinary failure during the move reverses it.
If the computer loses power or rollback itself fails, keep the sibling
`.rnc-rollback-*` directory for manual recovery. Do not start a second
update while recovery is pending.

For the Chinatown fix, run `python -B -m mods.open_beta.chinatown <staging-folder>`
on a fresh, verified extraction of the public 1.0 player to prepare a
candidate with updated mod files and player instructions. It rejects personal files and inputs that differ
from 1.0. Package the contents at the ZIP root and verify against the new
inventory. Fresh source builds apply the same changes during staging.
The game reconstructs the corner from the player's Classic installation.
Earlier builds sharing the same cache may retain the restored corner.
