"""Run a synthetic x64 loader with no player, renderer or game files."""
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest

from mods.open_beta.plugins import MODULES, PAYLOADS, SOURCE
from tools.open_beta.build import scan_defender

ROOT = Path(__file__).resolve().parents[1]


class NativePlugins(unittest.TestCase):
    def test_module_inventory(self):
        self.assertEqual(len(MODULES), 38)
        self.assertNotIn("VehicleDynamics", MODULES)
        self.assertNotIn("vehicle-dynamics", PAYLOADS.values())
        self.assertEqual(len(PAYLOADS), len(set(PAYLOADS.values())))
        for stem, (folder, component) in MODULES.items():
            self.assertRegex(stem, r"^[A-Za-z][A-Za-z0-9]+$")
            self.assertEqual(PAYLOADS[f"modloader/{folder}/{stem}.asi"], component)
            self.assertTrue((SOURCE / (stem + ".cpp")).is_file())

    def test_native_registry_matches_the_pack(self):
        # The bare engine must compile without reading the pack manifests.
        expected = [f'    {{"{stem}", L"modloader/{folder}/{stem}.asi"}},'
                    for stem, (folder, component) in MODULES.items()]
        bindings = (ROOT / "mods/open_beta/data/resources.tsv").read_text(encoding="utf-8").splitlines()
        for stem, (_, component) in MODULES.items():
            self.assertIn(f"native-module\t{stem}\t{component}", bindings)
        registry = ROOT / "src/engine/RncPlugins.inc"
        self.assertEqual(registry.read_text(encoding="utf-8").splitlines(), expected)

    def test_corona_batch_preserves_order_and_provider_halos(self):
        patch = (ROOT / "src/renderer/upstream.patch").read_text(encoding="utf-8")
        self.assertIn("const bool batch = !Re3EffectsHasHaloProvider()", patch)
        self.assertIn("if(!batch) Re3EffectsAlphaHalo(", patch)
        self.assertIn("fan[] = {0, 1, 2, 0, 2, 3}", patch)
        self.assertIn("if(next != raster || test != depthTest)", patch)
        self.assertEqual(patch.count("if(CoronaSprites::Append()) return;"), 2)
        self.assertEqual(patch.count("if(batch) CoronaSprites::Select(nullptr, false);"), 2)

    def test_sector_radius_matches_streaming_and_refreshes_after_map_changes(self):
        patch = (ROOT / "src/renderer/upstream.patch").read_text(encoding="utf-8")
        # Both scans must use the same extent for the frustum corners and
        # projected hull, including when a camera zooms between frames.
        scans = patch.split("+\tconst float sectorDistance = SceneryHost::sectorDistance();")
        self.assertEqual(len(scans), 3)
        for scan in scans[1:]:
            scan = scan.split("diff --git ", 1)[0]
            self.assertIn("* sectorDistance/f", scan)
            self.assertIn("ProjectedSectorCount(poly, *cammatrix, vw, sectorDistance,", scan)
            self.assertNotIn("LOD_DISTANCE)*Max(", scan)
        # Distant aircraft and trains are clumps, without a scenery LOD cap.
        self.assertIn("lists[ENTITYLIST_VEHICLES_OVERLAP].first", scans[1])
        self.assertIn("ProjectedSectorCount(poly, *cammatrix, vw, depth,", scans[1])
        live = (ROOT / "src/engine/integration/BetaLivePlacement.inc").read_text(encoding="utf-8")
        finish = live.split("void BetaLivePlacementFinish()", 1)[1].split("\n}", 1)[0]
        self.assertLess(finish.index("CFileLoader::LoadObjectInstance"), finish.index("SceneryReset();"))

    def test_scenery_shell_keeps_terrain_until_a_mate_is_approved(self):
        # LOD_land053 and LOD_land145 include adjacent roads that the aligned
        # near terrain lacks. A resident model alone must never replace them.
        host = (ROOT / "src/modloader/api/SceneryHost.inc").read_text(encoding="utf-8")
        prepare = host.split("static void prepare()", 1)[1].split("\n}", 1)[0]
        self.assertLess(prepare.index("if(useMate && useMate(mi->GetModelName())"),
                        prepare.index("models[mi].mate=slot;"))
        shell = host.split("static RpAtomic* shell(", 1)[1].split("\n}", 1)[0]
        before, guard, after = shell.partition("it->second.mate<0")
        self.assertTrue(guard)
        self.assertIn("select(mi,Gta2kHorizonLodDistance(d,limit(mi)))", before)
        self.assertNotIn("GetRelatedModel(", before)
        self.assertNotIn("RequestModel(", before)
        self.assertLess(after.index("return a;"), after.index("mi->GetRelatedModel()"))
        self.assertIn("handoff(row->second,select(other,0.f)", after)

        provider = (SOURCE / "SceneryLODs.cpp").read_text(encoding="utf-8")
        approved = provider.split("bool UseMate(", 1)[1].split("\n}", 1)[0]
        conditions = approved.split("return ", 1)[1].split(";", 1)[0].split("||")
        blocks = ("LODnhallbig", "LODpe_build_kb", "LODswcentralbld1", "LODswcentralbld4", "LODs_bildkb_4")
        self.assertCountEqual([c.strip() for c in conditions], [f'!_stricmp(name,"{n}")' for n in blocks])

    @unittest.skipUnless(os.name == "nt", "MSVC x64")
    def test_modules_are_the_providers(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        with TemporaryDirectory() as work:
            folder = Path(work)
            paths = {}
            rows = []
            build = [f'call "{setup}" >nul']
            compile_flags = f'cl /nologo /std:c++17 /EHsc /MT /I"{SOURCE}" /I"{ROOT}/src/modloader/api" /I"{ROOT}/src/engine/integration"'
            build.append(compile_flags + f' "{ROOT}/tests/SceneryRoof.cpp" /Fe:roofs.exe')
            checks = ("PlatformRegistry", "PlatformScenery", "RegionGrids", "PlatformColour",
                      "PortlandParking", "TeamCredits", "ModGroups")
            for name in checks:
                build.append(compile_flags + f' /I"{ROOT}/src/engine" /I"{ROOT}/src/gameplay" /I"{ROOT}/src/renderer" '
                             f'"{ROOT}/tests/{name}.cpp" /Fe:{name}.exe')
            for module in ("ManualReload", "BetaHud", "SkipStartupVideos"):
                label, component = MODULES[module]
                path = Path("modloader") / label / (module + ".asi")
                rows.append(f'{{"{module}",L"{path.as_posix()}"}},')
                dest = paths[module] = folder / path
                dest.parent.mkdir(parents=True)
                build.append(compile_flags + f' /LD /DRNC_PLUGIN_NAME=\\"{module}\\" '
                             f'"{SOURCE}/{module}.cpp" /Fe:"{dest}"')
            (folder / "RncPlugins.inc").write_text("\n".join(rows))
            shutil.copyfile(ROOT / "src/modloader/api/RncPlugin.cpp", folder / "RncPlugin.cpp")
            build.append(compile_flags + f' RncPlugin.cpp "{ROOT}/tests/NativePlugins.cpp" /Fe:probe.exe')
            subprocess.run(" && ".join(build), cwd=work, shell=True, check=True, creationflags=flags)
            scan_defender(folder)
            for name in checks:
                env = os.environ.copy()
                if name == "PortlandParking":
                    env["GTA_COLLECTION_TABLE_features"] = str(ROOT / "mods/open_beta/data/features.tsv")
                    env["GTA_COLLECTION_LOCATIONS"] = str(ROOT / "mods/open_beta/locations.dat")
                if name == "TeamCredits":
                    env["GTA_COLLECTION_CREDITS_TEAM"] = str(ROOT / "mods/open_beta/team.txt")
                if name == "ModGroups":
                    env["GTA_COLLECTION_MOD_GROUPS"] = str(ROOT / "mods/open_beta/menu.tsv")
                subprocess.run([folder / (name + ".exe")], cwd=work, env=env, timeout=15, check=True, creationflags=flags)
            # Reuse the same native binary with two replacement mod files.
            menu, team = folder / "second.tsv", folder / "second.txt"
            menu.write_text("title\tSecond profile\nstatus\t{enabled}/{total}\npack\tOne\n"
                            "mod\texample\tNew label\ncustom\tOther\n", encoding="ascii")
            team.write_text("New heading\nChanged name\n", encoding="ascii")
            subprocess.run([folder / "ModGroups.exe", "second"], cwd=work, timeout=15, check=True,
                           env=dict(os.environ, GTA_COLLECTION_MOD_GROUPS=str(menu), GTA_COLLECTION_CREDITS_TEAM=str(team)),
                           creationflags=flags)
            subprocess.run([folder / "roofs.exe"], cwd=work, timeout=15, check=True, creationflags=flags)
            def run(*args):
                subprocess.run([folder / "probe.exe", *args], cwd=ROOT, timeout=15,
                               env=dict(os.environ, GTA_COLLECTION_TABLE_resources=str(ROOT / "mods/open_beta/data/resources.tsv")),
                               check=True, creationflags=flags)
            ini = folder / "race-n-chase.ini"
            ini.write_text("[Game]\nDataPath=existing\n[Cutscenes]\nBlur=0\n")
            run("videos", ini)
            self.assertIn("DataPath=existing", ini.read_text())
            self.assertIn("Blur=0", ini.read_text())
            self.assertIn("SkipStartupVideos=1", ini.read_text())
            run()
            paths["ManualReload"].unlink()
            run("missing")
            shutil.copyfile(paths["BetaHud"], paths["ManualReload"])
            run("wrong-identity")
