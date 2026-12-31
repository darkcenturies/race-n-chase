"""Lossless derived-asset recipes for the paired private Beta export."""
from bisect import bisect_right
from collections import defaultdict
import gzip
import io
import wave
import hashlib
from pathlib import Path
import struct
import subprocess
from xml.etree import ElementTree as ET

TRACKS = ("head.wav", "lips.wav", "police.wav")
BANK = "/files/audio/sfx."
CORE_FILES = ("models/gta3.img", "models/gta3.dir", "data/main.scm")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def textures(data):
    if data[:4] != b'\x16\0\0\0':
        return
    offset = 12
    while offset + 12 <= len(data):
        tag, length = struct.unpack_from("<II", data, offset)
        end = offset + length + 12
        if end > len(data):
            raise ValueError("Invalid texture dictionary")
        if tag == 21:
            yield offset, data[offset:end]
        offset = end


def image(index):
    for sector, length, name in struct.iter_unpack("<II24s", index):
        if not length:
            continue
        yield sector * 2048, length * 2048, name.rstrip(b"\0").decode("ascii").lower()


def bind_members(parts, index, image_size, *, size_attr="size"):
    """Keep canonical IMG offsets and name the same spans in repacked archives."""
    if len(index) % 32:
        raise ValueError("Incomplete GTA III directory entry")
    members = sorted(image(index))
    starts, names = [], set()
    end = 0
    for start, size, name in members:
        if not name or name in names or any(c in name for c in "\0/\\:"):
            raise ValueError("Invalid or duplicate GTA III member " + name)
        if start < end or start + size > image_size:
            raise ValueError("Invalid GTA III member range for " + name)
        end = start + size
        starts.append(start)
        names.add(name)
    for part in parts:
        start, size = int(part.get("start", "0")), int(part.attrib[size_attr])
        slot = bisect_right(starts, start) - 1
        if slot < 0 or size <= 0:
            raise ValueError("Unmapped GTA III image span at " + str(start))
        origin, length, name = members[slot]
        if start + size > origin + length:
            raise ValueError("Image span outside GTA III member " + name)
        part.set("member", name)
        part.set("offset", str(start - origin))


def spans(base, data):
    """Match unaligned TKEY/TDAT sections as well as fixed-position edits."""
    blocks = {base[i:i+24]: i for i in range(0, len(base)-23, 24)}
    pos = 0
    while pos + 24 <= len(data):
        start = blocks.get(data[pos:pos+24])
        if start is None:
            pos += 1
            continue
        length = 24
        while start+length < len(base) and pos+length < len(data) and base[start+length] == data[pos+length]:
            length += 1
        yield pos, start, length
        pos += length


class Recipes:
    def __init__(self, base, archive):
        self.base, self.archive = Path(base), archive
        self.xml = ET.Element("assets")
        self.sources, self.chunks, self.models = {}, {}, {}
        self.literal = bytearray()
        self.pool = bytearray()
        self.offsets = {}
        self.audio = {}
        self.delivered = {}
        self.counts = defaultdict(int)
        img = self.source("models/gta3.img")
        for off, size, name in image(self.source("models/gta3.dir")):
            part = img[off:off+size]
            if name.endswith(".dff"):
                self.model(part, off)
            elif name.endswith(".txd"):
                self.dictionary("models/gta3.img", part, off)
        for file in self.base.rglob("*.txd"):
            key = file.relative_to(self.base).as_posix()
            self.dictionary(key, self.source(key), 0)

    def source(self, key):
        if key not in self.sources:
            self.sources[key] = (self.base / key).read_bytes()
        return self.sources[key]

    def model(self, data, offset):
        length = 12 + struct.unpack_from("<I", data, 4)[0]
        if length <= len(data):
            self.models[digest(data[:length])] = (offset, length)

    def dictionary(self, key, data, origin):
        for off, part in textures(data):
            self.chunks.setdefault(digest(part), (key, origin + off, len(part)))

    def literal_part(self, node, b):
        if b:
            ET.SubElement(node, "literal", start=str(len(self.literal)), size=str(len(b)))
            self.literal.extend(b)

    def track(self, node, name, data):
        pos = data.index(b"data") + 8
        length = struct.unpack_from("<I", data, pos-4)[0]
        fmt, channels, hz = struct.unpack_from("<HHI", data, 20)
        if fmt != 1 or data[34:36] != b"\x10\x00" or length % (channels*2):
            raise ValueError("Expected 16-bit PCM")
        args = ["ffmpeg", "-v", "error", "-i", "pipe:0", "-map_metadata", "-1", "-threads", "2"]
        flac = subprocess.run(args + ["-f", "flac", "pipe:1"], input=data,
                              check=True, stdout=subprocess.PIPE).stdout
        decoded = subprocess.run(args + ["-f", "s16le", "pipe:1"], input=flac,
                                 check=True, stdout=subprocess.PIPE).stdout
        if decoded != data[pos:pos+length]:
            raise ValueError("FLAC round trip failed for " + name)
        file = name[:-3] + "flac"
        self.audio[file] = flac
        self.literal_part(node, data[:pos])
        ET.SubElement(node, "flac", path=file, sha=digest(flac), size=str(length),
                      rate=str(hz), channels=str(channels))
        self.literal_part(node, data[pos+length:])
        self.counts["tracks"] += 1

    def copies(self, name, data):
        lower = name.lower()
        if name.endswith(BANK + "SDT"):
            original = self.source("audio/sfx.SDT")
            if len(original) != len(data) or len(data) % 20:
                raise ValueError("Unexpected sound table")
            for pos in range(0, len(data), 20):
                start = pos + (4 if original[pos:pos+4] != data[pos:pos+4] else 0)
                if original[start:pos+20] == data[start:pos+20]:
                    yield start, "audio/sfx.SDT", start, pos + 20 - start
        elif name.endswith(BANK + "RAW"):
            source = self.source("audio/sfx.RAW")
            old = list(struct.iter_unpack("<5I", self.source("audio/sfx.SDT")))
            new = list(struct.iter_unpack("<5I", self.archive.read(name[:-3] + "SDT")))
            if len(old) != len(new):
                raise ValueError("Unexpected sound index")
            for (p, size, *_), (q, n, *_) in zip(old, new):
                if size == n and data[q:q+n] == source[p:p+size]:
                    self.counts["sounds"] += 1
                    yield q, "audio/sfx.RAW", p, n
        elif lower.endswith(".img"):
            for pos, size, key in image(self.archive.read(name[:-3] + "dir")):
                if key.endswith(".dff"):
                    n = 12 + struct.unpack_from("<I", data, pos+4)[0]
                    part = self.models.get(digest(data[pos:pos+n]))
                    if part and n <= size:
                        self.counts["models"] += 1
                        yield pos, "models/gta3.img", *part
                elif key.endswith(".txd"):
                    yield from self.texture_copies(data[pos:pos+size], pos)
        elif lower.endswith("/alpha colt and uzi/files/models/generic/weapons.dff"):
            key = "models/generic/weapons.dff"
            for pos, start, length in spans(self.source(key), data):
                yield pos, key, start, length
        elif lower.endswith(".dff"):
            hit = self.models.get(digest(data))
            if hit:
                yield 0, "models/gta3.img", *hit
        elif lower.endswith(".txd"):
            yield from self.texture_copies(data, 0)
        elif lower.endswith(("/sfx.sdt", "/ped.ifp", "/main.scm", ".gxt", "/particle.cfg", "/main_d.scm")) and not name.endswith("/E3 Demo Mission/files/data/main.scm"):
            yield from self.file_copies(name, data)

    def file_copies(self, name, data):
        key = "/".join(name.split("/")[-2:])
        if key.lower() == "data/main_d.scm":
            key = "data/main.scm"
        if key.lower() == "text/english.gxt" and not (self.base / key).exists():
            key = "text/american.gxt"
        if (self.base / key).is_file():
            for pos, start, size in spans(self.source(key), data):
                yield pos, key, start, size

    def texture_copies(self, data, start):
        for pos, part in textures(data):
            hit = self.chunks.get(digest(part))
            if hit:
                self.counts["textures"] += 1
                yield start + pos, *hit

    def encode(self, name, dest, data):
        target = ET.Element("file", path=dest, sha=digest(data), size=str(len(data)))
        prior = self.delivered.get(target.get("sha"))
        if data and prior and not name.lower().endswith((".exe", ".dll", ".asi")):
            ET.SubElement(target, "reuse", path=prior, sha=digest(data), start="0", size=str(len(data)))
            self.counts["duplicates"] += 1
        elif "/PS2 Cutscene Dialogue/files/TEXT/" in name:
            key = "TEXT/" + Path(name).name
            source = self.archive.read("runtime/re3/" + key)
            last = 0
            for pos, start, size in spans(source, data):
                self.literal_part(target, data[last:pos])
                ET.SubElement(target, "reuse", path="runtime/re3/" + key, sha=digest(source), start=str(start), size=str(size))
                last = pos + size
            self.literal_part(target, data[last:])
        elif name.endswith(TRACKS) and name.startswith("modloader/"):
            self.track(target, name, data)
        else:
            parts = list(self.copies(name, data))
            if not parts:
                self.delivered[target.get("sha")] = dest
                return False
            last = 0
            for pos, key, start, length in parts:
                if pos < last or data[pos:pos+length] != self.source(key)[start:start+length]:
                    raise ValueError("Bad original span in " + name)
                self.literal_part(target, data[last:pos])
                ET.SubElement(target, "copy", source=key, start=str(start), size=str(length))
                last = pos + length
            self.literal_part(target, data[last:])
        self.xml.append(target)
        return True

    def publish(self, node, dest, save):
        """Install full loose assets locally. Share identical import blocks across mods."""
        if dest.startswith("modloader/") and Path(dest).suffix.lower() in {
                ".txd", ".dff", ".cfg", ".ifp", ".scm", ".gxt"} and self.literal:
            node.set("install", dest)
        if dest.lower().endswith("/sfx.raw"):
            self.samples(node, dest, save)
        for block in node.findall("literal"):
            start, size = int(block.get("start")), int(block.get("size"))
            data = self.literal[start:start + size]
            key = digest(data)
            if key not in self.offsets:
                self.offsets[key] = len(self.pool)
                self.pool.extend(data)
            block.set("start", str(self.offsets[key]))
        self.literal.clear()

    def samples(self, node, dest, save):
        """Ship changed PCM slots as ordinary mono WAVs, including consecutive edits."""
        index = self.archive.read(node.get("path")[:-3] + "SDT")
        slots = {off: (i, length, rate) for i, (off, length, rate, _, _) in
                 enumerate(struct.iter_unpack("<5I", index)) if length}
        parts, pos = list(node), 0
        del node[:]
        for part in parts:
            size = int(part.get("size"))
            if part.tag != "literal":
                node.append(part)
                pos += size
                continue
            start = int(part.get("start"))
            while size:
                slot, length, rate = slots[pos]
                if length > size or length % 2:
                    raise ValueError("Invalid sound bank entry")
                stream = io.BytesIO()
                with wave.open(stream, "wb") as wav:
                    wav.setparams((1, 2, rate, 0, "NONE", "not compressed"))
                    wav.writeframes(self.literal[start:start + length])
                data = stream.getvalue()
                path = dest[:-7] + f"sfx/{slot:04}.wav"
                save(path, data)
                ET.SubElement(node, "sample", path=path, sha=digest(data),
                              start=str(len(data) - length), size=str(length))
                size -= length
                start += length
                pos += length

    def write_sources(self):
        self.xml.set("validation", "outputs")
        # A Windows file can be referenced under more than one spelling. Give
        # every use one source row, including both particle.cfg recipes.
        names = {path.casefold(): path for path in CORE_FILES}
        archive_parts = []
        for part in self.xml.findall("file/copy"):
            path = part.attrib["source"]
            key = names.setdefault(path.casefold(), path)
            if key != path:
                if self.source(key) != self.source(path):
                    raise ValueError("Conflicting original files " + key + " and " + path)
                part.set("source", key)
            start, size = int(part.get("start", "0")), int(part.attrib["size"])
            if start < 0 or size <= 0 or start + size > len(self.source(key)):
                raise ValueError("Invalid original span in " + key)
            if key == "models/gta3.img":
                archive_parts.append(part)
        # Include hand-authored copies as well as automatically matched assets.
        if archive_parts:
            bind_members(archive_parts, self.source("models/gta3.dir"), len(self.source("models/gta3.img")))
        for path in sorted(names.values()):
            ET.SubElement(self.xml, "source", path=path, sha=digest(self.source(path)))

    def write(self, folder, save):
        if self.pool:
            save("engine/import.bin", self.pool)
            ET.SubElement(self.xml, "library", path="engine/import.bin", sha=digest(self.pool))
        self.write_sources()
        (folder / "recipes.gz").write_bytes(gzip.compress(ET.tostring(self.xml, encoding="utf-8"), mtime=0))
