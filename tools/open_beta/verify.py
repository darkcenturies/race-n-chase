"""Shared input paths and integrity checks."""
import hashlib
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
HERE = ROOT / "mods/open_beta/baseline"
HOST = "runtime/re3/gta3.exe"
PRESET = "profiles/Beta.ini"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require(value, message):
    if not value:
        raise ValueError(message)
