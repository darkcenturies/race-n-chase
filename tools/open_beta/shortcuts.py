"""Build the three portable Windows links with the same host and stable profile IDs."""
from pathlib import Path
from tempfile import TemporaryDirectory
from tools.open_beta.build import write_profile_shortcuts

ICON = "runtime/Race-n-Chase.ico"
LINK_ICON = ".\\" + ICON.replace("/", "\\")
SETUP = "Set up shortcuts.cmd"
BASE = "Race'n'Chase (GTA III).lnk"
LINKS = {
    BASE: '-modprof "GTA III Beta Story" --stock',
    'Open Beta - Demo.lnk': '-modprof "GTA III Beta"',
    'Open Beta - Story.lnk': '-modprof "GTA III Beta Story"',
}


def create_links(drive):
    # The temporary target must disappear so Explorer resolves the sibling runtime.
    # Stage at the drive root to keep personal paths out of the link metadata.
    with TemporaryDirectory(prefix=".rnc-links-", dir=drive) as directory:
        folder = Path(directory)
        write_profile_shortcuts(folder, LINKS, portable_target="runtime/re3/gta3.exe", icon=LINK_ICON)
        return {name: (folder / name).read_bytes() for name in LINKS}
