"""Bind two of the campaign's existing reconstructions to the optional Story component."""
from pathlib import Path


def performance(source, edit):
    host = "extras/DarkelSceneHost.cpp"
    inc = "BetaDarkelFace.inc"
    (source / "src/extras" / inc).write_bytes(Path(__file__).with_name(inc).read_bytes())
    edit(host, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
    edit(host, 'struct BoneState{', '#include "BetaDarkelFace.inc"\nstruct BoneState{')
    edit(host, 'alGetError();alGenBuffers', 'DarkelPerformance::current().analyse(pcm,count,rate);\n alGetError();alGenBuffers')
    edit(host, 'WriteBone(head,Copy(out));posedHead=entity;', """
        auto transform = Copy(out);
        if (entity == actors[0])
            DarkelPerformance::current().begin(entity->GetClump(), head.frame, transform, frame.time);
        WriteBone(head, transform);
        posedHead = entity;""")
    edit(host, 'if(entity==posedHead){RestoreBone(head);',
         'if(entity==posedHead){DarkelPerformance::current().restore(true);RestoreBone(head);')
    edit(host, 'if(posedHead){RestoreBone(head);',
         'if(posedHead){DarkelPerformance::current().restore(false);RestoreBone(head);')


def bind(source, edit):
    host = source / "src/extras/DarkelHost.cpp"
    if not host.exists():
        return
    performance(source, edit)
    root = Path(__file__).resolve().parents[2] / "src"
    dest = host.parent / "collection-darkel"
    for name in ("ExtendedGripMath.h", "source/ArtworkScale.h", "val/MenuImages.h",
                 "val/CharacterMath.h", "mod_api/CharacterService.h", "mod_api/MenuService.h",
                 "mod_api/DarkelService.h", "mod_api/DarkelMissionService.h",
                 "mod_api/DarkelSceneService.h", "val/DarkelModule.cpp", "val/DarkelModule.h",
                 "val/DarkelSceneModule.cpp", "val/DarkelSceneModule.h",
                 "val/DarkelMissionModule.cpp", "val/DarkelMissionModule.h"):
        target = dest / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes((root / name).read_bytes())

    package = "extras/collection-darkel/val/"
    service = package + "DarkelModule.cpp"
    for header in ("OptionalMod.h", "DarkelRewardModule.h"):
        edit(service, '#include "' + header + '"\n', "")
    edit(service, 'enabled && CampaignCollectionEnabled("valkyrie-darkel-missions",true)', "(enabled)")
    edit(service, "CampaignDarkelRewardStart();service.rewards=CampaignDarkelRewardApi();",
         "service.rewards=nullptr;")
    text = (source / "src" / service).read_text(encoding="latin1")
    edit(service, text[text.index('#ifdef _WIN32\n auto ini='):text.index('\n}\nvoid CampaignDarkelReset')], "")
    scene = package + "DarkelSceneModule.cpp"
    edit(scene, 'directory/"modloader/valkyrie-darkel-missions/anim"', 'directory/"anim/beta-darkel"')
    edit(scene, 'dialogueHeads=true', 'dialogueHeads=false')
    # Keep the contact strike positional. Its own tail ends before the next tap.
    edit(scene, 'rate=24000,count=4800;', 'rate=24000,count=12960;')
    edit(scene, 'i<count;++i){const float t=float(i)/rate;', 'i<4800;++i){const float t=float(i)/rate;')
    edit(scene, 'knock=h->sound_create', """
    for (int i = count - 1; i >= 0; --i) {
        auto bounce = [&](int ms) {
            const int j = i - 24 * ms;
            if (j < 1 || j >= 4799) return 0.f;
            return (pcm[j-1] + pcm[j] * 2 + pcm[j+1]) * .25f;
        };
        pcm[i] = int16_t(std::clamp(pcm[i] + .31f * bounce(86) + .21f * bounce(157)
                                  + .13f * bounce(243) + .08f * bounce(338), -32767.f, 32767.f));
    }
    knock=h->sound_create""")
    # Camera interpolation can finish before the audio clock. Native skips
    # already advance the scene clock to the final camera key (31 seconds).
    edit(scene, "(f.flags&RE3_DS_FINISHED)?2u:1u;",
         "(f.flags&RE3_DS_FINISHED) && f.time+20>=durationMs?2u:1u;")
    jobs = package + "DarkelMissionModule.cpp"
    for old, new in (
        ("order[]={1,2,0,3,4}", "order[]={1,0}"),
        ("i<5?order[i]", "i<2?order[i]"),
        ("i>=5)return;Reset", "i>=2)return;Reset"),
        ("selected<0 || selected>4 || !Enabled()", "selected<0 || selected!=Next() || !Enabled()"),
        ("mask<32?mask:0", "mask & 3u"),
        ("Darkel's five jobs are complete.", "Both Darkel jobs are complete."),
    ):
        edit(jobs, old, new)
    anchor = "const Re3DarkelService* Re3CampaignDarkel(){"
    edit("extras/DarkelHost.cpp", anchor, '''#include "CollectionFeatures.h"
#include "collection-darkel/val/DarkelModule.h"
''' + anchor + '''
 static const bool story=CollectionFeatures::BetaStory() && CollectionFeatures::Component("beta-darkel",false);
 if(story){
    static const auto* pack=[]{
        CampaignDarkelStart(std::filesystem::current_path());
        return CampaignDarkelApi();
    }();
    return pack;
 }''')
    # These two IFPs call Claude "player". Story can have a different name
    # (including playerp) bound to the same player slot.
    group = "animation/AnimBlendAssocGroup.cpp"
    edit(group, '#include "CharacterHost.h"',
         '#include "CharacterHost.h"\n#include "DarkelSceneHost.h"\n#include "CollectionFeatures.h"')
    edit(group, '#include "ModelInfo.h"', '#include "ModelInfo.h"\n#include "ModelIndices.h"')
    edit(group, 'CBaseModelInfo *model = GetModelFromName(anim->name);',
         '''CBaseModelInfo *model = CollectionFeatures::BetaStory() && Re3DarkelCutsceneActive()
            && !strcasecmp(anim->name, "player") ? CModelInfo::GetModelInfo(MI_PLAYER)
                                                 : GetModelFromName(anim->name);''')
    # Both shipped Story scripts use the same Diablo phone loops. Redirect at
    # the loop boundary, including saves already waiting for the second call.
    anchor = "int8 CRunningScript::ProcessOneCommand()\n{"
    edit("control/Script.cpp", anchor, anchor + r'''
    if (m_nIp == 48792 && CollectionFeatures::BetaStory() && CollectionFeatures::Component("beta-darkel", false)) {
        const auto* code = CTheScripts::ScriptSpace;
        if (CTheScripts::GetSizeOfVariableSpace() > 1120 &&
            !memcmp(code + 48787, "\x01\x00\x02\x14\x00\xd6\x00\x04\x00\x38\x00\x02\x5c\x04\x04\x01", 16) &&
            !memcmp(code + 49106, "\x01\x00\x02\x14\x00\xd6\x00\x04\x00\x38\x00\x02\x60\x04\x04\x01", 16)) {
            auto* duplicate = CTheScripts::GetPointerToScriptVariable(1116);
            if (*duplicate == 0 && *CTheScripts::GetPointerToScriptVariable(1112) == 1) {
                // Preserve the single progression point without awarding money,
                // increasing the pass count or changing the repeatable Turismo.
                *duplicate = 1;
                ++CStats::ProgressMade;
                m_nIp = 49111;
            }
        }
    }''')


def tunnel_voice(track):
    """Early reflections and a diffuse, filtered decay from the performance itself."""
    import io
    import wave
    import numpy as np
    from scipy.signal import butter, sosfilt, fftconvolve

    with wave.open(str(track)) as dry:
        if dry.getparams()[:4] != (1, 2, 24000, 744000):
            raise ValueError(f"Expected a 31 second mono 24 kHz take at {track}")
        voice = np.frombuffer(dry.readframes(744000), dtype="<i2").astype(float)
    impulse = np.zeros(27600)
    for ms, gain in ((41, .14), (86, .18), (157, .125), (243, .083), (338, .052), (467, .026)):
        impulse[ms * 24] = gain
    time = np.arange(len(impulse)) / 24000
    tail = np.random.default_rng(39).normal(size=len(time))
    impulse += tail * .0036 * np.exp(-time * 4.7) * (time > .075)
    walls = sosfilt(butter(2, (165, 4100), fs=24000, btype="bandpass", output="sos"), impulse)
    wet = fftconvolve(voice, walls)[:len(voice)]
    mix = voice + wet * np.interp(np.arange(len(voice)) / 24000,
                                 [0, 21, 22.5, 31], [1., 1., .57, .57])
    mix[-3600:] *= np.linspace(1., 0., 3600)
    out = io.BytesIO()
    with wave.open(out, "wb") as result:
        result.setparams((1, 2, 24000, 0, "NONE", ""))
        result.writeframes(np.rint(mix * (28300 / np.max(np.abs(mix)))).astype("<i2").tobytes())
    return out.getvalue()


def assets(pack):
    performances = Path(__file__).resolve().parents[2] / "assets/editions/iii-beta/darkel"
    data = {n: (pack / n).read_bytes() for n in ("gun_cane.dff", "gun_cane.txd")}
    for name in ("dk01", "dk03"):
        data[name + ".ifp"] = (pack / (name + ".ifp")).read_bytes()
        for ext in (".lines", ".dat"):
            data[name + ext] = (performances / (name + ext)).read_bytes()
        data[name + ".wav"] = tunnel_voice(performances / (name + ".wav"))
    return data


def install(collection, pack):
    from tools.collection.e3_weather import enable
    from tempfile import TemporaryDirectory
    edition = "GTA III Beta Story"
    profile = collection / "profiles" / edition / "enabled-mods.txt"
    profile.read_bytes()
    target = collection / "modloader" / edition / "Darkel Missions"
    files = {Path("files/anim/beta-darkel") / key: data for key, data in assets(pack).items()}
    from tools.collection.beta_darkel_rewards import reward_assets
    files.update(reward_assets(collection))
    files[Path("mod.xml")] = (
        '<mod schema="1" id="beta-darkel" name="Darkel Missions" category="Missions" '
        'engines="re3" defaultIn="GTA III Beta Story" />\n').encode()
    files[Path("trainer-locations.txt")] = b"beta-darkel|Darkel - Portland tunnel|1320 -371.5 15\n"
    if target.exists():
        import hashlib
        previous = {
            "dk01.dat": {
                "7f0d2d3a7272ddb27c5c9bf2f5bbea3293cfd2f8e7473491f1370b014ba9621d",
            },
            "dk01.lines": {
                "2359015e322924e30d8afb1f01713936e0d28a2c3a3043adeb968b7a2b47046f",
            },
            "dk01.wav": {
                "578e16b6bb67f76f8c59591a5211d242197899e2a8c013efc1a2fcad760d0de1",
                "b3692ac1af7c7578096e2efe78d295a2de4c223dbf1f261582ed6c232262c3f0",
            },
            "dk03.dat": {
                "0d4ef98f4eb97b0eaa0486950084bae47f9adbf12d1dd37c5af8a5ac5450ea19",
            },
            "dk03.lines": {
                "5f8f92f49d97420ef5016d9d3b61194cd055b3e3c5b83664ca5ffc4eb48c1460",
            },
            "dk03.wav": {
                "4b646aeff9a856acd5e815d7ca74695d2337bda55cd6c2601d4ff21ff857a734",
                "d417a69e9577dc67bba6db050755d7f045b2cdc4c4f18441af8a1af814480fd0",
            },
        }
        updates = {}
        for path, data in files.items():
            if not (target / path).exists() and path.parts[:2] == ("files", "models"):
                updates[path] = data
                continue
            current = (target / path).read_bytes()
            if current == data:
                continue
            if hashlib.sha256(current).hexdigest() not in previous.get(path.name, ()):
                raise ValueError(f"Existing custom content at {target / path}")
            updates[path] = data
        with TemporaryDirectory(dir=target.parent) as tmp:
            for path, data in updates.items():
                (Path(tmp) / path.name).write_bytes(data)
            for path in updates:
                (target / path).parent.mkdir(parents=True, exist_ok=True)
                (Path(tmp) / path.name).replace(target / path)
    else:
        with TemporaryDirectory(dir=target.parent) as tmp:
            for path, data in files.items():
                dest = Path(tmp) / "pack" / path
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(data)
            (Path(tmp) / "pack").rename(target)
    enable(profile, ["beta-darkel"])


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    parser.add_argument("pack", type=Path, help="Local GTA 2000 Darkel Mission Pack anim directory")
    parser.add_argument("laugh", nargs="?", help=argparse.SUPPRESS)  # Legacy command line.
    args = parser.parse_args()
    install(args.collection, args.pack)
