"""Read verified upstream source archives."""
from pathlib import Path
import zipfile

def archive_files(archive, prefixes=None):
    result = {}
    with zipfile.ZipFile(archive) as z:
        for entry in z.infolist():
            name = entry.filename.split('/', 1)[-1]
            if entry.is_dir() or not name or (prefixes and not name.startswith(tuple(prefixes))):
                continue
            if '..' in Path(name).parts or ':' in name or '\\' in name or name.startswith('/'):
                raise ValueError('Unsafe archive path: ' + name)
            result[name] = z.read(entry)
    return result
