"""Exercise the staged car and replay code with a stationary car and no renderer."""
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tests.engine import staged


class VehicleDoors(unittest.TestCase):
    def test_swing_belongs_to_physics(self):
        source = staged()
        car = source["vehicles/Automobile.cpp"]
        control = car.split("CAutomobile::ProcessControl(void)", 1)[1].split("\n}", 1)[0]
        self.assertEqual(control.count("ProcessSwingingDoor("), 8)
        self.assertEqual(car.count("ProcessSwingingDoor("), 9)  # includes the definition
        self.assertIn("->StoreDoorAngles();", source["core/main.cpp"])
        rotation = car.split("CAutomobile::SetDoorRotation(", 1)[1].split("\n}", 1)[0]
        self.assertNotIn("SpawnFlyingComponent", rotation)

    @unittest.skipUnless(shutil.which("cl"), "Requires the MSVC developer environment")
    def test_interpolation_and_final_rest(self):
        source = staged()
        car = source["vehicles/Automobile.cpp"]
        replay = source["control/Replay.cpp"]
        steps = car.index("CAutomobile::ProcessControl(void)")
        end = car.index("\n}", steps)
        start = car.rindex("if(GetModelIndex() == MI_DODO)", steps, end)
        nodes = car.index("static const struct { int32 component; eDoors door; } doorNodes")
        draw = car.index("for(i = 0; i < ARRAY_SIZE(doorNodes); i++)", nodes)
        update = replay.index("car->Doors[DOOR_FRONT_LEFT].m_fAngle = vp->door_angles")
        snippets = {
            "hinge.h": source["vehicles/Door.h"] + "\n" +
                       source["vehicles/Door.cpp"].split('#include "Door.h"', 1)[1],
            "step.inc": car[start:end],
            "parts.inc": car[nodes:car.index("\n};", nodes)+3],
            "draw.inc": car[draw:car.index("\n\t}", draw)+3],
            "motion.inc": car[car.index("void\nCAutomobile::ProcessSwingingDoor("):
                              car.index("void\nCAutomobile::SetDoorRotation(")],
            "replay.inc": replay[update:replay.index("if (vp->door_angles[0])", update)],
        }
        with TemporaryDirectory() as work:
            for name, body in snippets.items():
                (Path(work) / name).write_text(body, encoding="latin1")
            subprocess.run(["cl", "/nologo", "/std:c++17", "/EHsc", "/I.", "/Fedoors.exe",
                            str(Path(__file__).with_name("VehicleDoors.cpp").resolve())],
                           cwd=work, check=True)
            subprocess.run([Path(work) / "doors.exe"], cwd=work, check=True, timeout=15)
