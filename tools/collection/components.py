"""Split authored edition bundles into switchable components, retaining their saved identities."""
from fnmatch import fnmatchcase
from xml.etree import ElementTree as ET

# Each child inherits the old parent selection once. Paths are relative to the old payload.
# needs is a runtime eligibility condition, independent of the saved preference.
GROUPS = {
    "masks-campaign": [
        ("g2k-story", "GTA 2000 Story", "masks-campaign", "world/data/main.scm"),
        ("g2k-menu", "GTA 2000 Menu", "masks-campaign", ""),
        ("g2k-hud", "GTA 2000 HUD", "masks-campaign", "shared/models/hud.txd"),
        ("g2k-weapon-effects", "Alpha Weapon Audio, Icons & Poses", "masks-campaign", "world/anim/alpha-weapon-poses.ifp world/audio/alpha-weapons.* world/models/alpha-weapon-icons.txd"),
        ("g2k-radar", "GTA 2000 Radar Artwork", "masks-campaign", "world/models/core-radar.* world/models/campaign_map.txd"),
        ("g2k-fonts", "GTA 2000 Fonts", "masks-campaign", "shared/models/fonts.txd"),
    ],
    "forever-campaign": [
        ("forever-tommy", "Tommy Campaign", "", ""),
        ("forever-claude", "Claude Campaign", "forever-campaign", "data/forever/liberty/* data/forever-chase/* anim/foreverl3cuts.* audio/ff* txd/f3news.txd"),
        ("forever-duo", "Claude & Catalina Campaign", "forever-campaign", "anim/forever_partner.ifp audio/forever-partner/*"),
        ("forever-menu", "Forever Menu", "", "models/forever_ui.txd"),
        ("forever-hud", "Forever HUD", "", "models/hud.txd"),
        ("forever-radar", "Forever Radar", "", "models/forever_radar.txd"),
        ("forever-fonts", "Forever Fonts", "", "models/fonts.txd"),
        ("forever-travel", "Intercity Travel", "forever-campaign", "data/forever-visit.scm"),
        ("forever-cabin", "Flight Cabin", "forever-travel", "flight-cabin/*"),
        ("forever-traffic", "Liberty City Traffic & Parked Cars", "forever-campaign", ""),
        ("forever-pedestrians", "Liberty City Pedestrian Groups", "forever-campaign", ""),
        ("forever-skins", "Forever Extra Skins", "", "skins/*"),
    ],
    "iii-beta-demo": [
        ("e3-player", "Alex's Beta Claude", "", "models/iiibeta/* data/default.dat"),
        ("e3-fonts", "Basic Fonts", "", "models/fonts.txd"),
        ("e3-hud", "Beta HUD", "", ""),
        ("e3-loading", "Revival Loading Screen", "", "txd/loadsc0.txd"),
        ("e3-loading-hold", "Longer Loading Screens", "", ""),
        ("e3-startup", "E3 Demo Startup & Pause", "", ""),
    ],
    "iii-alpha-demo": [
        ("alpha-free-roam", "Alpha Free Roam", "iii-alpha-demo", "data/main.scm text/american.gxt"),
        ("alpha-hud", "Alpha HUD", "", "models/hud.txd"),
        ("alpha-radar", "Alpha Radar", "iii-alpha-demo", "models/gta3d_map.txd"),
        ("alpha-fonts", "Alpha Fonts", "", "models/fonts.txd data/fonts.dat"),
        ("alpha-handling", "Alpha Handling", "", "data/handling.cfg"),
        ("alpha-particles", "Alpha Particles", "", "models/particle.txd data/particle.cfg"),
        ("alpha-car-colors", "Alpha Car Colors", "", "data/carcols.dat"),
        ("alpha-ped-behaviour", "Alpha Pedestrian Behaviour", "", "data/ped.dat data/pedgrp.dat data/pedstats.dat data/pedstatsbk.dat"),
        ("alpha-weapons", "Alpha Weapon Models & Handling", "", "models/generic/weapons.dff models/coll/weapons.col data/weapon.dat"),
        ("alpha-weather", "Alpha Weather", "", "data/timecyc.dat"),
    ],
    "vc-beta-demo": [
        ("vc-beta-missions", "VC Beta Missions", "vc-beta-demo", "data/main.scm text/*"),
        ("vc-beta-menu", "VC Beta Menu", "", "models/fronten2.txd"),
        ("vc-beta-hud", "VC Beta HUD", "", "models/hud.txd"),
        ("vc-beta-loading", "VC Beta Loading Screen", "", "txd/intro4.txd"),
        ("vc-beta-skins", "VC Beta Player Skins", "", "skins/* models/generic/player.bmp"),
        ("vc-beta-wheels", "VC Beta Wheels & Car Colors", "", "models/generic/wheels.* data/carcols.dat"),
        ("vc-beta-particles", "VC Beta Particles", "", "models/particle.txd"),
        ("vc-beta-weather", "VC Beta Weather", "", "data/timecyc.dat"),
        ("vc-beta-flash", "VC Beta Flash FM", "", "audio/flash.adf"),
    ],
    "valkyrie-sa-characters": [
        ("g2k-sa-catalina", "San Andreas Catalina", "", "models/cat* models/cs_cat.* anim/*_cat.anm anim/bet.ifp"),
    ],
    "valkyrie-beta-character-pack": [("g2k-beta-catalina", "Beta Catalina", "", "models/catalina*")],
    "alpha-edition-assets": [
        ("g2k-exhaust", "Alpha Exhaust", "masks-campaign", "exhaust.txd"),
        ("g2k-newspaper", "Alpha Newspaper", "masks-campaign", "screens/news.txd"),
    ],
    "valkyrie-campaign-radio": [
        ("g2k-station-" + id, label, "masks-campaign", "audio/" + pattern)
        for id, label, pattern in (
            ("country", "Country Western", "country-western.mp3"), ("game", "Game Radio", "game-radio.wav"),
            ("liberty-fm", "Liberty FM", "liberty-fm.mp3"), ("soul", "Liberty Soul FM", "liberty-soul-fm.mp3"),
            ("lips", "Lips 106", "lips-106.wav"), ("msx", "MSX FM", "msx-fm.mp3"), ("orbit", "OR-BIT", "or-bit.mp3"))
    ],
    "romaniandavid-alpha-assets": [
        ("rd-alpha-luigi", "RomanianDavid - Alpha Luigi", "", "models/luigi-*"),
        ("rd-alpha-maria", "RomanianDavid - Alpha Maria", "", "models/maria-*"),
        ("rd-alpha-robber", "RomanianDavid - Robber & Briefcase", "", "models/robber*"),
        ("rd-alpha-glasses", "RomanianDavid - Catalina Glasses", "", "models/catalina-*"),
    ],
}
NAMES = {
    "valkyrie-sa-characters": "San Andreas Claude", "masks-campaign": "GTA 2000 World", "forever-campaign": "Liberty City World", "iii-beta-demo": "E3 Demo Mission",
    "iii-alpha-demo": "Alpha Portland World", "vc-beta-demo": "VC Beta World",
    "extended-manual-reload": "Manual Reload", "valkyrie-resources": "GTA 2000 Radio Logos",
    "valkyrie-campaign-radio": "WLLC The Zone", "valkyrie-classic-skins": "Classic 2D Character Skins",
    "valkyrie-gta1-protagonists": "GTA 1 Protagonists - 3D Models",
    "valkyrie-modern-catalina": "Modern Catalina Model & Animations",
    "valkyrie-development-claude": "Claude Alpha & Concept Outfits",
    "valkyrie-beta-character-pack": "Beta Claude", "romaniandavid-alpha-assets": "RomanianDavid - Alpha Claude",
    "valkyrie-alpha-bank": "Bank Robbery Catalina & Scene Animation", "valkyrie-darkel-missions": "Darkel Mission Pack",
    "valkyrie-buskers": "Belleville Park Street Musicians", "valkyrie-talking-heads": "Animated Dialogue Portraits",
    "restoredguy-restored-mapping": "Portland Props & Trees", "valkyrie-portland-industry": "Portland Industrial Effects",
    "alpha-edition-assets": "Alpha Particle Effects", "valkyrie-gta2-effects": "GTA 2 Fireballs",
    "valkyrie-radar-symbols": "Alpha Radar Bonus Icons", "valkyrie-timecycles": "Beta Weather & Lighting",
    "valkyrie-trainer-settings": "Trainer", "valkyrie-reclined-occupants": "Reclined Vehicle Poses",
    "valkyrie-menu-logos": "GTA 2000 Menu Logos", "valkyrie-menu-music": "Tom Novy Menu Music",
    "valkyrie-profile-menu": "Claude Profile Artwork",
}


def rename_folders(root, catalog):
    """Update player-facing folder names after the old native layout has been processed."""
    moves = []
    for mod in catalog.getroot():
        name = NAMES.get(mod.get("id"))
        if not name:
            continue
        scope = root / "modloader" / mod.get("scope")
        folder, dest = scope / mod.get("folder"), scope / name.replace("&", "and")
        if folder == dest:
            continue
        if folder.exists() and dest.exists():
            raise ValueError(f"Existing folder at {dest}")
        if not folder.exists() and not dest.exists():
            raise ValueError(f"Missing mod folder at {folder}")
        moves.append((folder, dest, mod))
    for folder, dest, mod in moves:
        if folder.exists():
            folder.rename(dest)
        mod.set("folder", dest.name)


def linked_hud_default(data, key=b"e3-hud"):
    """Offer the HUD once when introducing the component to an existing linked pair."""
    lines = data.splitlines(keepends=True)
    if any(line.strip().partition(b"=")[0].strip() == key for line in lines):
        return data  # Includes explicit PausedMods selections.
    headers = [i for i, line in enumerate(lines) if line.strip() == b"[Profiles.Beta.IncludeMods]"]
    if len(headers) != 1:
        raise ValueError("Expected one shared Beta selection")
    i = headers[0]
    end = b"\r\n" if b"\r\n" in data else b"\n"
    if not lines[i].endswith(b"\n"):
        lines[i] += end
    lines.insert(i + 1, key + end)
    return b"".join(lines)


def split(root, catalog):
    """Preflight destinations before moving files. Reruns can resume an interrupted split."""
    entries = catalog.getroot()
    journal = root / "runtime/.component-migration"
    resume = set(journal.read_text(encoding="utf-8").splitlines()) if journal.exists() else set()
    started = set()
    planned, directories = [], []
    for parent in list(entries):
        pid = parent.get("id")
        if pid in NAMES:
            parent.set("name", NAMES[pid])
        scope = root / "modloader" / parent.get("scope")
        folder = scope / parent.get("folder")
        native = parent.get("nativeFolder")
        source = folder if native else folder / "files"
        if native and parent.get("layout") != "loose":
            source = folder / "native"
        for key, name, needs, patterns in GROUPS.get(pid, ()):
            # Keep the existing on-disk font dictionary and custom replacements.
            relative = "Beta HUD Fonts" if key == "e3-fonts" else name.replace("&", "and")
            dst = scope / relative
            payload = dst if native else dst / "files"
            attrs = dict(schema="1", id=key, name=name, engines=parent.get("engines"), scope=parent.get("scope"),
                         folder=relative, componentOf=pid, needs=needs, defaultEnabled="true")
            if key == "e3-hud":
                # SelectShared records the first offer so later opt-outs stick.
                attrs["defaultIn"] = "GTA III Beta"
            if native:
                attrs.update(mountAs=native, layout="loose")
            if parent.get("category"):
                attrs["category"] = parent.get("category")
            current = next((mod for mod in entries if mod.get("id") == key), None)
            if current is not None and current.get("scope") == "shared" and current.findall("previous"):
                continue
            if current is None:
                if key not in resume and dst.exists() and any(dst.iterdir()):
                    raise ValueError(f"Existing mod folder would be claimed by {name}: {dst}")
                started.add(key)
                ET.SubElement(entries, "mod", attrs)
            elif current.get("componentOf") != pid or current.get("folder") != relative:
                raise ValueError(f"Duplicate component identity: {key}")
            if current is not None:
                if key == "e3-fonts" and current.get("name") == "Beta HUD Fonts":
                    current.set("name", name)
                if key == "e3-hud":
                    current.set("defaultIn", attrs["defaultIn"])
            directories.append(payload)
            if key == "vc-beta-missions" and (source / "audio/int_m2.wav").is_file():
                patterns += " audio/int_m2.wav"
            for pattern in patterns.split():
                matches = [f for f in source.rglob("*") if f.is_file() and fnmatchcase(f.relative_to(source).as_posix().lower(), pattern)]
                already = [f for f in payload.rglob("*") if f.is_file() and fnmatchcase(f.relative_to(payload).as_posix().lower(), pattern)]
                if not matches and not already:
                    raise ValueError(f"{pid}: missing asset {pattern}")
                planned.extend((f, payload / f.relative_to(source)) for f in matches)
        # Native modules still look up the radio fallback at its established logical path.
        if pid == "valkyrie-resources":
            src = folder / "audio/IRON.mp3"
            iron = next((mod for mod in entries if mod.get("id") == "valkyrie-iron-radio"), None)
            if iron is not None and src.exists():
                planned.append((src, scope / iron.get("folder") / "fallback/IRON.mp3"))
    # The native effects and skin readers use these descriptors for the whole family.
    # Mount only the descriptors when a split component is active on its own.
    world = next((mod for mod in entries if mod.get("id") == "masks-campaign"), None)
    if world is not None:
        scope = root / "modloader" / world.get("scope")
        foundation = scope / world.get("folder") / "foundation"
        for owner, files in (("alpha-edition-assets", ("edition-assets.pack",)),
                             ("valkyrie-sa-characters", ("gta2k-characters.pack", "models.ini"))):
            mod = next((row for row in entries if row.get("id") == owner), None)
            if mod is not None:
                for file in files:
                    source = scope / mod.get("folder") / file
                    if source.exists():
                        planned.append((source, foundation / owner / file))
    if len(set(f for f, _ in planned)) != len(planned) or any(t.exists() for _, t in planned):
        raise ValueError("Component files overlap existing assets")
    if started:
        journal.parent.mkdir(parents=True, exist_ok=True)
        temporary = journal.with_suffix(".pending")
        temporary.write_text("\n".join(sorted(started | resume)), encoding="utf-8")
        temporary.replace(journal)
    for d in directories:
        d.mkdir(parents=True, exist_ok=True)
    for f, t in planned:
        t.parent.mkdir(parents=True, exist_ok=True)
        f.rename(t)

    for entry in entries:
        if entry.get("id") == "e3-fonts":
            from tools.collection.beta_fonts import upgrade_stock
            upgrade_stock(root / "modloader" / entry.get("scope") / entry.get("folder") / "files/models/fonts.txd")
        if entry.get("id") == "vc-beta-missions":
            from tools.collection.vice_intro import supply_office_location
            supply_office_location(root / "modloader" / entry.get("scope") / entry.get("folder"))

    if world is not None:
        supply_hud_numbers(root, entries)

    linked = root / "profiles/Beta.ini"
    if "e3-hud" in started and linked.is_file():
        before = linked.read_bytes()
        after = linked_hud_default(before)
        if before != after:
            temporary = linked.with_suffix(".ini.pending")
            temporary.write_bytes(after)
            temporary.replace(linked)


def supply_hud_numbers(root, entries):
    """The HUD and Fonts switches independently own their copy of the digit artwork."""
    from tools.build_assets import dictionary, txd

    def asset(key, filename):
        row = entries.find(f"mod[@id='{key}']")
        return root / "modloader" / row.get("scope") / row.get("folder") / "shared/models" / filename

    hud = asset("g2k-hud", "hud.txd")
    version, textures = dictionary(hud.read_bytes())
    if "font3" in textures:
        return
    _, faces = dictionary(asset("g2k-fonts", "fonts.txd").read_bytes())
    textures["font3"] = faces["font3"]
    temporary = hud.with_suffix(".txd.pending")
    temporary.write_bytes(txd(version, [data for _, data in textures.values()]))
    temporary.replace(hud)
