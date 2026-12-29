"""Record the tested source and inventory of an in-place development deployment."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from .verify import ROOT, digest, require


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()


def record(folder, base, commit, inventory):
    # The caller supplies the three values from its reviewed build, never
    # inferred from editable preferences or the installed folder's timestamp.
    require(re.fullmatch(r'open-beta-win64-(?:0|[1-9]\d{0,5})(?:\.(?:0|[1-9]\d{0,5})){1,3}(?:-R[1-9]\d{0,5})?', base, re.ASCII),
            'Use a stable Open Beta base tag')
    require(re.fullmatch('[a-f0-9]{40}', commit) and re.fullmatch('[a-f0-9]{64}', inventory),
            'Use the full source commit and tested inventory SHA-256')
    source = git('rev-parse', '--verify', 'refs/tags/' + base + '^{commit}')
    for old, new in [(source, commit), (commit, 'origin/main')]:
        require(git('merge-base', old, new) == old, 'Expected a merged build descended from the base tag')

    root = folder.absolute()
    def local(name):
        path = root / name
        require(path.resolve(strict=True) == path and path.is_file(), f'Unexpected file {name}')
        return path

    manifest = local('engine/manifest.json')
    require(digest(manifest) == inventory, 'The installed inventory differs from the build result')
    files = json.loads(manifest.read_bytes())
    for name in ('re3.exe', 're3.pdb', 'engine/layout.gz', 'engine/recipes.gz'):
        require(digest(local(name)) == files[name], f'Unexpected release component {name}')

    path = root / 'userfiles/development.json'
    require(path.parent.resolve() == path.parent and not path.is_symlink(), 'Redirected user folder')
    path.parent.mkdir(exist_ok=True)
    data = dict(Format=1, Base=base, Commit=commit, Inventory=inventory)
    if path.exists():
        require(path.stat().st_size <= 1024, 'Unexpected local receipt')
        old = json.loads(local('userfiles/development.json').read_bytes())
        require(set(old) == set(data) and old['Format'] == 1 and
                re.fullmatch('[a-f0-9]{40}', old['Commit']) and
                git('merge-base', old['Commit'], commit) == old['Commit'],
                'Refusing to overwrite an unrelated file or record an older development build')
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as temp:
        temp.write((json.dumps(data, indent=2) + '\n').encode())
    try:
        require(digest(manifest) == inventory, 'Installation changed during registration')
        os.replace(temp.name, path)
    finally:
        Path(temp.name).unlink(missing_ok=True)
    print(path, commit, inventory)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('folder', type=Path)
    cli.add_argument('base')
    cli.add_argument('commit')
    cli.add_argument('inventory')
    args = cli.parse_args()
    record(args.folder, args.base, args.commit, args.inventory)
