"""Obtain exact upstream inputs without copying game assets into source trees."""
import hashlib
import json
import shutil
import urllib.request
import zipfile
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[1]

def fetch(name, destination):
    pin = json.loads((ROOT / 'config/dependencies.json').read_text())[name]
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    if not destination.exists():
        with urllib.request.urlopen(pin['url'], timeout=120) as response:
            destination.write_bytes(response.read())
    if hashlib.sha256(destination.read_bytes()).hexdigest() != pin['sha256']:
        raise ValueError('Dependency archive hash differs: ' + name)
    return destination

def extract(archive, output, prefixes=None):
    output = Path(output)
    with zipfile.ZipFile(archive) as source:
        for entry in source.infolist():
            relative = entry.filename.split('/', 1)[-1]
            if not relative or entry.is_dir():
                continue
            name = PurePosixPath(relative)
            if name.is_absolute() or '..' in name.parts or '\\' in relative or ':' in relative:
                raise ValueError('Unsafe dependency archive path')
            if prefixes and not relative.startswith(tuple(prefixes)):
                continue
            target = output / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(source.read(entry))

if __name__ == '__main__':
    work = ROOT / 'work'
    upstream = fetch('engine', work / 'engine.zip')
    fetch('librw', work / 'librw.zip')
    fetch('modloader', work / 'modloader.zip')
    extract(upstream, work / 'sdk', ['vendor/openal-soft/', 'vendor/mpg123/'])
    extract(work / 'modloader.zip', work / 'modloader')
    shutil.copyfile(ROOT / 'tools/modloader.cmake', work / 'modloader/CMakeLists.txt')
    print('Verified engine, librw and native Mod Loader archive pins.')
