"""Exercise the actual input gate without needing a game installation."""
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


class DamChoice(unittest.TestCase):
    @unittest.skipUnless(shutil.which("cl"), "Requires the MSVC developer environment")
    def test_decision_is_deliberate(self):
        cpp = r"""
#include "BetaDamChoice.h"
#include <cassert>
int main() {
    using C = BetaDamChoice;
    C choose;
    assert(choose.Poll(0, true, false, 550) == C::Waiting);
    assert(choose.Poll(9999, true, false, 550) == C::Waiting);
    assert(choose.Poll(10000, false, false, 550) == C::Waiting);
    assert(choose.Poll(10100, true, true, 550) == C::Waiting);
    assert(choose.Poll(10200, true, false, 550) == C::Waiting);
    assert(choose.Poll(10300, false, false, 550) == C::Waiting);
    assert(choose.Poll(10400, true, false, 550) == C::Execute);
    choose = {};
    assert(choose.Poll(0, false, true, 550) == C::Waiting);
    assert(choose.Poll(900, false, true, 550) == C::Waiting);
    assert(choose.Poll(1000, false, false, 550) == C::Waiting);
    assert(choose.Poll(1200, false, true, 550) == C::Waiting);
    assert(choose.Poll(1749, false, true, 550) == C::Waiting);
    assert(choose.Poll(1750, false, false, 550) == C::Waiting);
    assert(choose.Poll(3600000, false, false, 550) == C::Waiting);
    assert(choose.Poll(3600200, false, true, 550) == C::Waiting);
    assert(choose.Poll(3600750, false, true, 550) == C::WalkAway);
}
"""
        inc = Path(__file__).resolve().parents[1] / "src/engine/integration"
        with TemporaryDirectory() as work:
            (Path(work) / "probe.cpp").write_text(cpp, encoding="utf-8")
            subprocess.run(["cl", "/nologo", "/std:c++17", "/EHsc", f"/I{inc}", "probe.cpp"],
                           cwd=work, check=True)
            subprocess.run([Path(work) / "probe.exe"], cwd=work, check=True, timeout=15)
