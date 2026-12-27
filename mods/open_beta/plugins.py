"""Map the Open Beta native modules to their installed paths."""
import json
from pathlib import Path

SOURCE = Path(__file__).with_name("native")
MODULES = json.loads((SOURCE / "modules.json").read_bytes())
MODULES.update(json.loads((SOURCE / "extra.json").read_bytes()))
MODULES.update(json.loads((SOURCE / "inner.json").read_bytes()))
PAYLOADS = {f"modloader/{folder}/{stem}.asi": component
            for stem, (folder, component) in MODULES.items()}
