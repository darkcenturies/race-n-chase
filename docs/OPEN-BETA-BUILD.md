# Build Open Beta

Use the private Windows x64 workstation with a signed-in desktop, active Microsoft Defender,
the [build dependencies](BUILDING.md), PowerShell 7, Git LFS, GitHub CLI, pywin32 and psutil.
Use a trusted private repository and a dedicated runner. Only dispatch reviewed main.
The job requires a GPU and a separate unswitched desktop for gameplay.
Do not register a runner as a background service on a noninteractive desktop.

## One-job runner

Extract a verified [GitHub Actions runner](https://github.com/actions/runner/releases)
outside the checkout. Use a short path. With both repositories on clean fetched main,
run the following in PowerShell with a GitHub account that administers this private repository.

```powershell
./standalone/run_candidate.ps1 -Config $config -Runner $runner
```

This provisions a [just-in-time runner](https://docs.github.com/en/rest/actions/self-hosted-runners),
dispatches **Build Open Beta** on main and listens for one job. Monitor the job in Actions.
For a dedicated runner already configured with the `rnc-open-beta` label and
`RNC_BUILD_CONFIG`, choose **Actions → Build Open Beta → Run workflow** on main instead.
The default reserve is 100 GB. Set `-ReserveGB` or the workflow input only for a separately
approved lower reserve. Keep the runner and credentials outside the build and export paths.

## Local inputs

Store a JSON object outside both repositories. Values are absolute paths on the runner.
Keep it private. Do not add saves, personal settings or game files to GitHub.

| Key | Path |
| --- | --- |
| private | Clean private Collection checkout with the paired pack and local LFS objects |
| scratch | Existing short, writable temporary directory on the output drive |
| game | Clean original PC game directory |
| cache | Dedicated source cache including title.ppm and pinned dependencies |
| zip | Locked 1.0 asset archive |
| header | Pinned dr_flac.h |
| effects | Reviewed effects.txd |
| collection | Collection input root with the approved mod assets and shared PixelGFX configuration |
| pixel | Paired PixelGFX module |
| dxvk | Reviewed DXVK 3.1.1 x64 d3d9.dll for verification only |

The candidate copies only approved cache entries after verifying their hashes.
Supply the pinned title artwork locally. The dependency fetchers can fill in
missing packages. The compiler receives a separate directory containing only
the two verified .NET SDK headers. The builder checks the full set of resolved
cache files and records their hashes before gameplay.

Run the identical builder locally with a fresh external output path if needed.

```powershell
python -B -m standalone.candidate --config $config --output $output
```

## Acceptance and distribution

Real-time Defender detections during gameplay take precedence over a clean staging
scan. The runner records the player hash and stops new builds on that workstation
while its local security review is pending. Follow the [security hold procedure](../PUBLISHING.md).

For each target the builder writes a separate local JSON record under
`%LOCALAPPDATA%\Race-n-Chase\build-evidence`. Match the run ID and attempt to the
Actions log. The record includes source revisions, input hashes, compiled outputs,
package hashes and the per-file manifest. It survives temporary directory cleanup.
It contains no binaries or saves and stays outside the upload. A record documents
what was built and does not establish that the candidate passed.

The workflow builds two separate targets in fresh work directories.

1. The QA target runs startup checks on every profile and [restarts Story at three
   mission points](QA.md#startup-gate). The test archive and extracted game stay
   in scratch storage. The reports are named `qa-startup.json` and `qa-slots.json`.
2. The player target uses the same pinned inputs without the automated controller.
   The builder checks source and compiled target records, archive CRCs, layout,
   player identity and per-file hashes. It rejects the QA executable, stray test
   output and unexpected debug files. CLEO Redux requires the matching `re3.pdb`.
   The final scan and digest checks cover the player ZIP and updater.

The two executable hashes appear separately in `build-info.json`. A successful
job still requires gameplay acceptance of the actual player before publication.
The QA run cannot establish player gameplay or lift a security hold.

Only a successful job uploads the allowlisted candidate and reports as a seven-day private
artifact. It does not publish a release or change the installed player. Download the
artifact from the run, extract the outer artifact once and keep the updater, manifest and
checksums beside the inner ZIP. Follow the [publication checklist](../PUBLISHING.md).
