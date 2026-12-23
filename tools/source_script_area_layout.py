"""Fingerprint the active campaign's marked backward-branch loops."""
from tools.scm_gta3 import decode, schema_text

MISSION_BASE = 128 * 1024

def loop_ranges(section):
    mission = section['index'] >= 0
    base = MISSION_BASE if mission else section['start']
    def pc(at):return base + at - section['start']
    marked = [pc(c['end']) for c in section['commands'] if
              c['name'].startswith('LOCATE_') or c['name'] == 'DRAW_SPHERE' or
              ('AREA' in c['name'] and any(n in c['name'] for n in ('PLAYER', 'CHAR', 'CAR', 'OBJECT')))]
    loops = set()
    for c in section['commands']:
        if c['name'] not in ('GOTO', 'GOTO_IF_FALSE', 'GOTO_IF_TRUE'):continue
        target = c['args'][0]['value']
        target = MISSION_BASE - target if target < 0 else target
        end = pc(c['end'])
        if base <= target < pc(c['at']) and any(target <= at < end for at in marked):
            loops.add((target, end))
    return sorted(loops, key=lambda r: (r[1]-r[0], r))

def fingerprint(data):
    value = 14695981039346656037
    for byte in data:value = ((value ^ byte) * 1099511628211) & ((1 << 64)-1)
    return value

def layout_header(root, header, debug):
    from tools.game_workspace import plan
    from tools.game_content import select
    path = select(plan(root/'game'))['gta3d-campaign/data/main.scm']
    data = path.read_bytes()
    _, sections = decode(data, schema_text(header, debug))
    loops, bodies = [], []
    for section in sections:
        ranges = loop_ranges(section)
        if not ranges:continue
        first = len(loops);loops.extend(ranges)
        mission = section['index'] >= 0
        # The pinned SCRIPT_NAME handler lowercases the eight-byte label.
        names = sorted({str(c['args'][0]['value'])[:8].lower() for c in section['commands'] if c['name']=='SCRIPT_NAME'}) if mission else ['']
        for name in names:
            bodies.append((name, MISSION_BASE if mission else section['start'],
                           section['end']-section['start'], fingerprint(data[section['start']:section['end']]),
                           mission, first, len(ranges)))
    lines = ['#pragma once', '#include <cstdint>',
             'struct Gta2kAreaLoop {unsigned begin,end;};',
             'struct Gta2kAreaBody {const char* name;unsigned start,size;std::uint64_t hash;bool mission;unsigned first,count;};',
             'inline constexpr Gta2kAreaLoop gta2kAreaLoops[]={']
    lines += ['{%d,%d},' % row for row in loops]
    lines += ['};', 'inline constexpr Gta2kAreaBody gta2kAreaBodies[]={']
    lines += ['{"%s",%d,%d,0x%016xull,%s,%d,%d},' % (name,start,size,digest,str(mission).lower(),first,count)
              for name,start,size,digest,mission,first,count in bodies]
    return ('\n'.join(lines+['};', ''])).encode()
