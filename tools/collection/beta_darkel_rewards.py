"""Story-only Darkel unlocks. Import two existing GTA 2000 inventory entries."""
from pathlib import Path
import struct


def reward_assets(collection):
    pack = (Path(collection) / "modloader/GTA 2000/GTA 2000 Weapons"
            / "Alpha Weapon Models and Handling/parts")
    world = pack / "native/world"
    names = {b'aw_magnum': 5584, b'aw_minigun': 5587}
    image, index = bytearray(), bytearray()
    for model in names:
        for ext in (b'.dff', b'.txd'):
            name = model + ext
            data = (pack / 'assets/alpha-weapons' / name.decode()).read_bytes()
            if not data:
                raise ValueError(f'Empty model asset {name}')
            sectors = (len(data)+2047)//2048
            index.extend(struct.pack('<II24s', len(image)//2048, sectors, name))
            image.extend(data.ljust(sectors*2048, b'\0'))

    collision = (world / 'models/alpha-weapon-bounds.col').read_bytes()
    bounds = {}
    while collision:
        size = struct.unpack_from('<I', collision, 4)[0] + 8
        if size < 32 or size > len(collision):
            raise ValueError('Bad collision record')
        bounds[collision[8:30].split(b'\0')[0].lower()] = collision[:size]
        collision = collision[size:]
    ide = (world / 'data/alpha-weapons.ide').read_bytes().splitlines()
    rows = (world / 'data/weapon.dat').read_bytes().splitlines()
    definitions, entries = [], []
    for model, slot in names.items():
        definition, = [line for line in ide if line.split(b',')[0].strip() == str(slot).encode()]
        entry, = [line for line in rows if line.split() and line.split()[0].lower() == model[3:]]
        if (definition.split(b',')[1].strip() != model or int(entry.split()[-2]) != slot
                or len(entry) >= 255 or len(entry.split()) != 22):
            raise ValueError(f'Mismatched Story model {model}')
        definitions.append(definition)
        entries.append(entry)
    base = Path('files/models')
    return {
        base/'betadk.img': bytes(image), base/'betadk.dir': bytes(index),
        base/'betadk.col': b''.join(bounds[name] for name in names),
        base/'betadk.ide': b'\n'.join([b'objs', *definitions, b'end', b'']),
        base/'betadk.tbl': b'\n'.join(entries) + b'\n',
        base/'betadk.dat': (b'CDIMAGE MODELS\\BETADK.IMG\nIDE MODELS\\BETADK.IDE\n'
                            b'COLFILE 0 MODELS\\BETADK.COL\nEXIT\n'),
    }


def bind_rewards(source, edit):
    jobs = 'extras/collection-darkel/val/DarkelMissionModule.cpp'
    for old, new in (
        ('"Business Is Bad","Cold Reception"', '"Bad Business","I Scream, You Scream"'),
        ("Reward: Darkel's modified launcher.", 'Reward: Minigun.'),
        ('Reward: three jars of stinky mixture.', 'Reward: Magnum.'),
        ('"Darkel launcher","Three jars of stinky mixture"', '"Minigun","Magnum"'),
    ):
        edit(jobs, old, new)

    # This separate archive is loaded only with the Story component. Retain the
    # selected edition's table, including higher-priority custom overrides.
    edit('core/Game.cpp', 'CFileLoader::LoadLevel(datFile);',
         r'''if (CollectionFeatures::StoryDarkel())
        CFileLoader::LoadLevel("MODELS\\BETADK.DAT");
    CFileLoader::LoadLevel(datFile);''')
    anchor = 'if (buflen <= 0) return;'
    edit('weapons/WeaponInfo.cpp', anchor, anchor + r'''
    if (!worldTable && CollectionFeatures::StoryDarkel()) {
        CFileMgr::SetDir("");
        char extra[512];
        int fd = CFileMgr::OpenFile("MODELS\\BETADK.TBL","rb");
        if (fd) {
            const int n = CFileMgr::Read(fd,extra,sizeof(extra));
            CFileMgr::CloseFile(fd);
            if (n > 0 && n < int(sizeof(extra)) && extra[n-1] == '\n' &&
                buflen + n < int(sizeof(work_buff))) {
                std::memmove(work_buff+n,work_buff,buflen);
                std::memcpy(work_buff,extra,n);
                buflen += n;
                work_buff[buflen] = 0;
            }
        }
    }''')
    # The 2000 host also has map-wide test spawns and an old rifle-slot alias.
    # Neither may unlock a Story reward before its own job.
    edit('extras/AlphaWeaponHost.cpp', 'if (int32(now-nextScan) < 0) return;',
         'if (CollectionFeatures::StoryDarkel()) return;\n    if (int32(now-nextScan) < 0) return;')
    pickup = 'control/Pickups.cpp'
    edit(pickup, '#include "AlphaWeaponHost.h"', '#include "AlphaWeaponHost.h"\n#include "CollectionFeatures.h"')
    edit(pickup, 'if (m_eModelIndex == MI_M16) m_eModelIndex = 5587;',
         'if (!CollectionFeatures::StoryDarkel() && m_eModelIndex == MI_M16) m_eModelIndex = 5587;')
    edit(pickup, 'case WEAPONTYPE_M16: return 5587;',
         'case WEAPONTYPE_M16: return CollectionFeatures::StoryDarkel() ? MI_M16 : 5587;')
    edit(pickup, 'case MI_M16: return WEAPONTYPE_MINIGUN;',
         'case MI_M16: return CollectionFeatures::StoryDarkel() ? WEAPONTYPE_M16 : WEAPONTYPE_MINIGUN;')
    ped = 'peds/Ped.cpp'
    edit(ped, 'if (weaponType == WEAPONTYPE_M16) weaponType = WEAPONTYPE_MINIGUN;',
         'if (!CollectionFeatures::StoryDarkel() && weaponType == WEAPONTYPE_M16) weaponType = WEAPONTYPE_MINIGUN;', True)
    edit(ped, 'm_weapons[WEAPONTYPE_M16].Initialise(WEAPONTYPE_UNARMED, 0);',
         'if (!CollectionFeatures::StoryDarkel()) m_weapons[WEAPONTYPE_M16].Initialise(WEAPONTYPE_UNARMED, 0);')
    edit(ped, 'if (legacyRifleAmmo >= 0 &&', 'if (!CollectionFeatures::StoryDarkel() && legacyRifleAmmo >= 0 &&')
    for script in ('control/Script2.cpp', 'control/Script3.cpp', 'control/Script6.cpp'):
        edit(script, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        edit(script, 'if (ScriptParams[1] == WEAPONTYPE_M16) ScriptParams[1] = WEAPONTYPE_MINIGUN;',
             'if (!CollectionFeatures::StoryDarkel() && ScriptParams[1] == WEAPONTYPE_M16) ScriptParams[1] = WEAPONTYPE_MINIGUN;', True)
    edit('control/Darkel.cpp', 'if (weaponType == WEAPONTYPE_M16) weaponType = WEAPONTYPE_MINIGUN;',
         'if (!CollectionFeatures::StoryDarkel() && weaponType == WEAPONTYPE_M16) weaponType = WEAPONTYPE_MINIGUN;')

    host = 'extras/DarkelMissionHost.cpp'
    filename = 'BetaDarkelRewards.inc'
    (source/'src/extras'/filename).write_bytes(Path(__file__).with_name(filename).read_bytes())
    edit(host, '#include "DarkelMissionHost.h"', '#include "DarkelMissionHost.h"\n#include "Pickups.h"\n#include "User.h"\n#include "Hud.h"')
    edit(host, 'void Reward(void*,int32_t job){', '''#include "BetaDarkelRewards.inc"
void Reward(void*,int32_t job){
    if (CollectionFeatures::StoryDarkel()) {
        StoryRewards::grant(job);
        StoryRewards::queuePage(job);
        return;
    }''')
    edit(host, 'Re3DarkelWeaponsUpdate(status.completed);',
         'StoryRewards::update(status.completed,status.active!=0);Re3DarkelWeaponsUpdate(status.completed);')
    anchor = 'void Re3DarkelTimerDisplay(COnscreenTimer*display){'
    edit(host, anchor, '''bool StoryDarkelCountActive() {
    const auto* service = Service();
    if (!service) return false;
    Re3DarkelMissionStatus status{};
    status.size = sizeof(status);
    service->status(service->user,&host,&status);
    return status.active && status.job == 0;
}
''' + anchor)
    for function in ('Re3DarkelReset', 'Re3DarkelPrepareSave'):
        anchor = 'void ' + function + '(){'
        edit(host, anchor, anchor + 'StoryRewards::reset();')
