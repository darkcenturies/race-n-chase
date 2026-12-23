"""Compile the one-mission E3 floor demo for GTA III's SCM interpreter."""

import struct

from tools.scm_gta3 import decode


# Match the recorded sidewalk at Luigi's. The delivery route remains authored.
START_HOUR = 22
START = (916.72, -411.8, 15.1)
START_HEADING = 144.35
PICKUP_GARAGE = (1191.5, -872.0, 14.0)
PICKUP = (1191.5, -873.0, -100.0)
# Use the first safehouse garage bounds from the original GTA III script.
# Script control opens its existing shutter without enabling save storage.
DELIVERY_GARAGE_BOUNDS = (891.25, -315.5, 7.6875, 898.375, -311.0625, 12.6875)
DELIVERY_BAY = (894.8125, -313.25, 7.8125)
PARKING_RADIUS = (2.0, 1.5, 2.5)
SCRIPT_GARAGE = 19  # GARAGE_FOR_SCRIPT_TO_OPEN_AND_CLOSE
DELIVERY_GARAGE = 24  # SCM global byte offset
CAR = 129  # Stallion in classic default.ide
PICKUP_BLIP_BLUE = 0x00398CFF  # The shared navigation palette's mission-arrow blue.
RECOVERY_BLIP_RED = 0xFF0000FF
RECOVERY_TIMER = 28  # SCM global byte offset used by the native onscreen clock.
RECOVERY_MS = 10 * 60 * 1000
BLIP_WORLD_ONLY = 1
BLIP_WORLD_AND_RADAR = 3
BLINK_HALF_PERIOD_MS = 400

BRIEFINGS = {
    'E3PASS': 'DEMO COMPLETE',
}


def variable(offset, local=False):
    return struct.pack('<BH', 3 if local else 2, offset)


class Section:
    def __init__(self, commands, start, mission=False):
        self.commands = {name: (code, len(kinds)) for code, (name, kinds) in commands.items()}
        self.start = start
        self.mission = mission
        self.code = bytearray()
        self.labels = {}
        self.branches = []

    def op(self, name, *args, inverted=False):
        code, count = self.commands[name]
        if len(args) != count:
            raise ValueError(f'{name} expects {count} operands')
        self.code.extend(struct.pack('<H', code | (0x8000 if inverted else 0)))
        for arg in args:
            if isinstance(arg, bytes):
                self.code.extend(arg)
            elif isinstance(arg, float):
                self.code.extend(struct.pack('<Bh', 6, round(arg * 16)))
            elif isinstance(arg, str):
                encoded = arg.encode('ascii')
                if len(encoded) > 8:
                    raise ValueError(f'SCM label is longer than eight bytes: {arg}')
                self.code.extend(encoded.ljust(8, b'\0'))
            else:
                self.code.extend(struct.pack('<Bi' if arg < 0 else '<BI', 1, arg))

    def label(self, name):
        if name in self.labels:
            raise ValueError(f'Duplicate SCM label: {name}')
        self.labels[name] = len(self.code)

    def branch(self, opcode, label):
        self.branches.append((len(self.code) + 3, label))
        self.op(opcode, 0)

    def until(self, condition, *args, loop, inverted=False):
        self.op('ANDOR', 0)
        self.op(condition, *args, inverted=inverted)
        self.branch('GOTO_IF_FALSE', loop)

    def finish(self):
        for offset, label in self.branches:
            target = self.labels[label]
            if self.mission and not target:
                raise ValueError('SCM mission-relative branches cannot target byte zero')
            struct.pack_into('<i', self.code, offset, -target if self.mission else self.start + target)
        return bytes(self.code)


def intro(commands, start):
    main = Section(commands, start)
    player, active, finished, on_mission = (variable(offset) for offset in (8, 12, 16, 20))
    main.op('SCRIPT_NAME', 'E3DEMO')
    main.op('SET_INTRO_IS_PLAYING', 0)
    main.op('DECLARE_MISSION_FLAG', on_mission)
    main.op('DO_FADE', 0, 0)
    main.op('SET_TIME_OF_DAY', START_HOUR, 0)
    main.op('FORCE_WEATHER_NOW', 0)
    garage = variable(DELIVERY_GARAGE)
    main.op('SET_GARAGE', *DELIVERY_GARAGE_BOUNDS, SCRIPT_GARAGE, garage)
    main.op('NO_SPECIAL_CAMERA_FOR_THIS_GARAGE', garage)
    main.op('LOAD_SCENE', *START)
    main.op('CREATE_PLAYER', 0, START[0], START[1], -100.0, player)
    main.label('ready')
    main.op('WAIT', 0)
    main.until('IS_PLAYER_PLAYING', player, loop='ready')
    main.until('IS_PLAYER_IN_ANY_CAR', player, loop='ready', inverted=True)
    main.op('LOAD_SCENE', *START)
    main.op('SET_PLAYER_COORDINATES', player, START[0], START[1], -100.0)
    main.op('SET_PLAYER_HEADING', player, START_HEADING)
    main.op('SET_CAMERA_BEHIND_PLAYER')
    main.op('CLOSE_GARAGE', garage)
    main.op('CLEAR_WANTED_LEVEL', player)
    main.op('SET_TIME_OF_DAY', START_HOUR, 0)
    main.op('DO_FADE', 500, 1)
    main.op('SET_VAR_INT', active, 1)
    main.op('LOAD_AND_LAUNCH_MISSION_INTERNAL', 0)
    main.label('running')
    main.op('WAIT', 250)
    main.until('IS_INT_VAR_EQUAL_TO_NUMBER', active, 0, loop='running')
    main.op('ANDOR', 0)
    main.op('IS_INT_VAR_EQUAL_TO_NUMBER', finished, 1)
    main.branch('GOTO_IF_FALSE', 'retry')
    main.op('TERMINATE_THIS_SCRIPT')
    main.label('retry')
    main.op('WAIT', 1500)
    main.branch('GOTO', 'ready')
    return main.finish()


def run_delivery(commands):
    mission = Section(commands, 0, mission=True)
    player, active, finished, on_mission = (variable(offset) for offset in (8, 12, 16, 20))
    car, blip, delivered = (variable(index, local=True) for index in (0, 1, 2))
    blip_display = variable(3, local=True)
    recovering = variable(4, local=True)
    countdown = variable(RECOVERY_TIMER)
    timer_a = variable(16, local=True)
    garage = variable(DELIVERY_GARAGE)

    def check_car():
        mission.op('ANDOR', 0)
        mission.op('IS_CAR_DEAD', car, inverted=True)
        mission.branch('GOTO_IF_FALSE', 'car_lost')

    mission.op('SCRIPT_NAME', 'E3JOB')
    mission.op('SET_VAR_INT', on_mission, 1)
    mission.op('SET_LVAR_INT', blip, -1)
    mission.op('REQUEST_MODEL', CAR)
    mission.op('LOAD_ALL_MODELS_NOW')
    mission.op('CREATE_CAR', CAR, *PICKUP, car)
    mission.op('SET_CAR_HEADING', car, 315.0)
    mission.op('MARK_MODEL_AS_NO_LONGER_NEEDED', CAR)
    mission.branch('GOSUB', 'delivery')
    # The interpreter unwinds to here on death or arrest. The separate active
    # flag holds the supervisor until cleanup finishes.
    mission.op('CLEAR_ONSCREEN_TIMER', countdown)
    mission.op('SET_VAR_INT', on_mission, 0)
    mission.op('REMOVE_BLIP', blip)
    mission.op('ANDOR', 0)
    mission.op('IS_INT_VAR_EQUAL_TO_NUMBER', finished, 1)
    mission.branch('GOTO_IF_FALSE', 'failed')
    mission.op('PRINT_BIG', 'E3PASS', 5000, 1)
    mission.branch('GOTO', 'cleanup')
    mission.label('failed')
    mission.until('IS_INT_LVAR_EQUAL_TO_NUMBER', delivered, 0, loop='cleanup')
    mission.label('safe_delete')
    mission.op('WAIT', 0)
    mission.until('IS_PLAYER_IN_ANY_CAR', player, loop='safe_delete', inverted=True)
    mission.op('DELETE_CAR', car)
    mission.label('cleanup')
    mission.op('MISSION_HAS_FINISHED')
    mission.op('SET_VAR_INT', active, 0)
    mission.op('TERMINATE_THIS_SCRIPT')

    mission.label('delivery')
    mission.op('ADD_BLIP_FOR_CAR', car, blip)
    mission.op('CHANGE_BLIP_COLOUR', blip, PICKUP_BLIP_BLUE)
    mission.op('SET_LVAR_INT', recovering, 0)
    mission.label('start_blink')
    mission.op('SET_LVAR_INT', blip_display, BLIP_WORLD_AND_RADAR)
    mission.label('update_blip')
    mission.op('CHANGE_BLIP_DISPLAY', blip, blip_display)
    mission.op('SET_LVAR_INT', timer_a, 0)
    mission.label('take')
    mission.op('WAIT', 0)
    check_car()
    mission.until('IS_INT_LVAR_EQUAL_TO_NUMBER', recovering, 1, loop='check_entry')
    mission.until('IS_INT_VAR_EQUAL_TO_NUMBER', countdown, 0, loop='check_entry')
    mission.label('critical_retry')
    mission.op('RESTART_CRITICAL_MISSION', *START, START_HEADING)
    mission.branch('GOTO', 'return')
    mission.label('check_entry')
    mission.until('IS_PLAYER_IN_CAR', player, car, loop='blink')
    mission.op('CLEAR_ONSCREEN_TIMER', countdown)

    mission.op('REMOVE_BLIP', blip)
    mission.op('ADD_BLIP_FOR_COORD', *DELIVERY_BAY, blip)
    mission.op('OPEN_GARAGE', garage)
    mission.label('drive')
    mission.op('WAIT', 0)
    check_car()
    mission.until('IS_PLAYER_IN_CAR', player, car, loop='return_to_car')
    mission.until('LOCATE_STOPPED_CAR_3D', car, *DELIVERY_BAY, *PARKING_RADIUS, 1, loop='drive')
    mission.until('DOES_GARAGE_CONTAIN_CAR', garage, car, loop='drive')
    mission.label('park')
    mission.op('WAIT', 0)
    check_car()
    mission.until('DOES_GARAGE_CONTAIN_CAR', garage, car, loop='drive')
    mission.until('IS_CAR_STOPPED', car, loop='drive')
    mission.until('IS_PLAYER_IN_ANY_CAR', player, loop='park', inverted=True)
    # Once the player leaves a car they parked, the delivery is complete.
    # Traffic, streaming and damage cannot send the return leg back to the lot.
    mission.op('SET_LVAR_INT', delivered, 1)
    mission.op('MARK_CAR_AS_NO_LONGER_NEEDED', car)
    mission.op('REMOVE_BLIP', blip)
    mission.op('ADD_BLIP_FOR_COORD', *PICKUP_GARAGE, blip)
    mission.label('walk')
    mission.op('WAIT', 0)
    mission.until('LOCATE_PLAYER_ON_FOOT_3D', player, *PICKUP_GARAGE, 3.0, 3.0, 3.0, 1, loop='walk')
    mission.op('SET_VAR_INT', finished, 1)
    mission.label('return')
    mission.op('RETURN')

    # On foot, normal cleanup already leads to a fresh attempt. A seated
    # player needs the same native detachment as expiry before safe_delete.
    mission.label('car_lost')
    mission.until('IS_PLAYER_PLAYING', player, loop='return')
    mission.until('IS_PLAYER_IN_ANY_CAR', player, loop='return')
    mission.branch('GOTO', 'critical_retry')

    mission.label('blink')
    mission.until('IS_INT_LVAR_GREATER_OR_EQUAL_TO_NUMBER', timer_a, BLINK_HALF_PERIOD_MS, loop='take')
    # 3 and 1 are complements around 4. Keep the world arrow in both phases.
    mission.op('SET_LVAR_INT', timer_a, BLIP_WORLD_ONLY + BLIP_WORLD_AND_RADAR)
    mission.op('SUB_INT_LVAR_FROM_INT_LVAR', timer_a, blip_display)
    mission.op('SET_LVAR_INT_TO_LVAR_INT', blip_display, timer_a)
    mission.branch('GOTO', 'update_blip')

    mission.label('return_to_car')
    mission.op('REMOVE_BLIP', blip)
    mission.op('ADD_BLIP_FOR_CAR', car, blip)
    mission.op('CHANGE_BLIP_COLOUR', blip, RECOVERY_BLIP_RED)
    mission.op('CHANGE_BLIP_SCALE', blip, 1)
    mission.op('SET_LVAR_INT', recovering, 1)
    mission.op('SET_VAR_INT', countdown, RECOVERY_MS)
    mission.op('DISPLAY_ONSCREEN_TIMER', countdown)
    mission.branch('GOTO', 'start_blink')
    return mission.finish()


def script(template, commands):
    variables = struct.unpack_from('<I', template, 3)[0]
    objects = struct.unpack_from('<I', template, variables + 3)[0]
    old_start = struct.unpack_from('<I', template, objects + 3)[0]
    old_size, _, count = struct.unpack_from('<IIH', template, objects + 8)
    if count or old_start != objects + 20 or not RECOVERY_TIMER + 4 <= variables < objects < old_size <= len(template):
        raise ValueError('Expected the pinned freeroam script header')
    header = bytearray(template[:old_start] + b'\0' * 4)
    start = len(header)
    main = intro(commands, start)
    mission = run_delivery(commands)
    mission_offset = start + len(main)
    struct.pack_into('<I', header, objects + 3, start)
    struct.pack_into('<IIHHI', header, objects + 8, mission_offset, len(mission), 1, 0, mission_offset)
    result = bytes(header) + main + mission
    decode(result, commands)
    return result
