"""Emit the pinned title artwork for the Open Beta magazine."""
from hashlib import sha256

TITLE = "0084c631dd0f512aca0ed2f89f766fdd573611f915495f0c522ce4979651aa6e"


def magazine_title(art):
    header = b"P6\n111 96\n255\n"
    data = art.read_bytes()
    if sha256(data).hexdigest() != TITLE or not data.startswith(header) or len(data) != len(header) + 111 * 96 * 3:
        raise ValueError(f"Expected the approved 111 x 96 RGB title. Check Git LFS for {art}")
    rgb = data[len(header):]
    return "".join(",".join(map(str, rgb[i:i+48])) + ",\n" for i in range(0, len(rgb), 48))
