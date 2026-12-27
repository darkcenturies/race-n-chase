"""Compare the GTA III build inputs with their upstream branches. Requires GitHub CLI."""

import json
import os
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[1]
# Only the GTA III inputs in Fetch.cmake. The default x87 branch targets Vice City.
BRANCHES = {"engine": "master", "hez": "master", "rw": "hez-gta", "modloader": "modloader-re3"}
PREFIX = {"engine": "engine/", "hez": "engine/", "rw": "engine/vendor/librw/", "modloader": "modloader/"}


def sources():
    paths = {}
    for folder in ("src", "mods"):
        for file in (ROOT / folder).glob("*/sources.txt"):
            for line in file.read_text(encoding="utf-8").splitlines():
                if line and line[0].islower():
                    origin, destination, *_ = line.split("|")
                    paths[destination] = origin
    return paths


def github(endpoint):
    return json.loads(subprocess.check_output(
        ["gh", "api", "--hostname", "github.com", "repos/" + endpoint], timeout=30))


def inspect(key, pin, paths, get=github):
    repo, base = pin["repository"], pin["revision"]
    branch = BRANCHES[key]
    head = get(f"{repo}/branches/{branch}")["commit"]["sha"]
    if not all(re.fullmatch("[0-9a-f]{40}", sha) for sha in (base, head)):
        raise ValueError("Invalid commit ID")
    title = f"### {repo} ({branch})"
    if head == base:
        return True, f"{title}\nCurrent at `{base[:10]}`."

    url = f"{repo}/compare/{base}...{head}"
    diff = get(url)
    if diff["status"] not in ("ahead", "behind", "diverged"):
        raise ValueError("Unexpected comparison status")
    lines = [title, f"[Review changes](https://github.com/{url}) - {diff['status']} "
             f"({int(diff['ahead_by'])} ahead, {int(diff['behind_by'])} behind the pin)"]
    files = diff["files"]
    changed = {PREFIX[key] + item[field] for item in files
               for field in ("filename", "previous_filename") if field in item}
    # A change in one fork can affect a file we actually take from the other.
    for path in sorted(changed.intersection(paths)):
        origin = paths[path]
        note = "direct input" if origin == key else f"review separately, supplied by {origin}"
        lines.append(f"- `{path}` - {note}")
    if key == "modloader":
        lines.append("Also check the full src and include directories copied by the build.")
    if len(files) >= 300:
        lines.append("GitHub may have truncated the file list. Review the complete diff.")
    return False, "\n".join(lines)


def main(get=github):
    pins = json.loads((ROOT / "dependencies/dependencies.json").read_text(encoding="utf-8"))
    paths = sources()
    report = []
    current = True
    for key in BRANCHES:
        try:
            ok, section = inspect(key, pins[key], paths, get)
        except (OSError, subprocess.SubprocessError, KeyError, TypeError, ValueError):
            ok, section = False, f"### {key}\nCheck failed. Verify the branch, pin and GitHub access."
        report.append(section)
        current &= ok
    if not current:
        report.append("Review required. No pins were changed.")
    message = "\n\n".join(report)
    print(message)
    if summary := os.getenv("GITHUB_STEP_SUMMARY"):
        with open(summary, "a", encoding="utf-8") as file:
            print(message, file=file)
    return 0 if current else 1


if __name__ == "__main__":
    raise SystemExit(main())
