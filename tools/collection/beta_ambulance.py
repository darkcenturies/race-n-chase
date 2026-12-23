"""Original III SCM for mission 11. Keep every other mission and save address fixed."""
from tools.collection.beta_jobs import Code, Global

# Patient dispatch areas and ambulance doors follow the three III hospitals.
# Radio reach and timing are our own tuning, in world units and milliseconds.
AREAS = (
    (1, (778., 1540., -1110., 0.), (1141.5, -595.1875, 13.875), (1149.125, -597.3125), 450.),
    (2, (-192., 545., -1626., 98.), (178.5, -23.5625, 15.1875), (182.75, -15.75), 740.),
    (3, (-1300., -414., -608.75, 380.), (-1255.5, -144.375, 57.75), (-1246.75, -139.0625), 600.),
)
TEXT = {
    'BALEV': 'LEVEL',
    'BANEW': 'LEVEL UP!',
    'BATITLE': 'CRAZY AMBULANCE',
    'BAINTRO': "LET'S SAVE SOME LIVES!",
    'BASTART': '~g~Take the injured people ~w~to the Hospital.',
    'BAQUICK': '~g~Quick! Take me ~w~to the Hospital!',
    'BARANGE': '~g~The ambulance radio is out of range, get closer ~w~to the Hospital!',
    'BACK5': 'Checkpoint!!! Health delivered to hideout.',
    'BACK10': 'Checkpoint!!! Adrenaline delivered to hideout.',
    'BACHECK': 'Checkpoint!!!',
    'BADEAD': '~r~You were supposed to save them, you MURDERER!',
    'BATIME': '~r~You thought you had all day? PATHETIC!',
    'BACANC': '~r~Too hard for you, eh CHICKEN SHIT?',
    'BASTOP': 'AMBULANCE MISSION CANCELLED',
    'BALOST': '~r~The ambulance is wrecked. Call the coroner!',
    'BAFAIL': 'AMBULANCE MISSION FAILED',
    'BABAD': '~r~Dispatch cannot find a clear route. Try another location.',
    'BAWIN': 'AMBULANCE MISSIONS COMPLETE!',
    'BASPRNT': 'YOU WILL NEVER GET TIRED!',
    'BAPASS': 'Ambulance missions complete! You will never get tired when running!',
}


def ambulance(commands, exclusions):
    c = Code(commands)
    e, mark, unless = c.emit, c.mark, c.unless
    player, busy, on_duty, lives, rewards = map(Global, (528, 828, 1484, 4312, 4316))
    # Original assignment owns bytes 5100..5463. The last word previously
    # held a float speed divisor. Only exact integer checkpoint tags count.
    (timer, van, radio, controller, count, saved, health, old_health, damage, seats, capacity,
     area, score, hint, boarded, clinic, drop, award, level, tries, cancel, current, state,
     trace, lost, ready, x, y, z, saved_run, extra) = map(Global, range(5100, 5224, 4))
    slots = [tuple(map(Global, range(p, p+12, 4))) for p in range(5224, 5404, 12)]
    (hx, hy, hz, doorx, doory, px, py, pz, dx, dy, limit, rx, ry, spread, checkpoint) = map(Global, range(5404, 5464, 4))

    def seti(dst, src):
        e('SET_VAR_INT_TO_VAR_INT' if isinstance(src, Global) else 'SET_VAR_INT', dst, src)

    def eq(var, value):
        return ('IS_INT_VAR_EQUAL_TO_INT_VAR' if isinstance(value, Global) else 'IS_INT_VAR_EQUAL_TO_NUMBER', var, value)

    def distance(ax, ay):
        for result, coord, home in ((dx, ax, hx), (dy, ay, hy)):
            e('SET_VAR_FLOAT_TO_VAR_FLOAT', result, coord)
            e('SUB_FLOAT_VAR_FROM_FLOAT_VAR', result, home)
            e('MULT_FLOAT_VAR_BY_FLOAT_VAR', result, result)
        e('ADD_FLOAT_VAR_TO_FLOAT_VAR', dx, dy)
        e('SQRT', dx, spread)

    def gosub(key):
        e('GOSUB', key)

    def go(key):
        e('GOTO', key)

    def signal(available):
        # Leave the hospital on the radar so the player can find the way back.
        e('FREEZE_ONSCREEN_TIMER', 0 if available else 1)
        for i, (_, blip, status) in enumerate(slots):
            skip = ('show' if available else 'hide') + str(i)
            unless(skip, ('IS_INT_VAR_GREATER_THAN_NUMBER', status, 0),
                   ('IS_NUMBER_GREATER_THAN_INT_VAR', 3, status))
            e('CHANGE_BLIP_DISPLAY', blip, 3 if available else 0)
            mark(skip)

    # Death/arrest unwinds to the first GOSUB's caller in the III interpreter.
    gosub('shift')
    gosub('cleanup')
    e('TERMINATE_THIS_SCRIPT')
    mark('shift')
    seti(busy, 1)
    seti(on_duty, 1)
    e('SCRIPT_NAME', 'BAMEDIC')
    for shared in (saved_run, cancel, ready, lost, clinic, timer, extra):
        seti(shared, 0)
    for _, _, status in slots:
        seti(status, 0)
    seti(level, 1)
    for start in (5, 10):
        unless('skip'+str(start), eq(checkpoint, start))
        seti(level, start+1)
        mark('skip'+str(start))
    unless('cancel', ('IS_PLAYER_IN_MODEL', player, 106))
    e('STORE_CAR_PLAYER_IS_IN', player, van)
    e('GET_CAR_HEALTH', van, old_health)
    e('GET_MAXIMUM_NUMBER_OF_PASSENGERS', van, capacity)
    for island, _, coords, door, radius in AREAS:
        unless('other'+str(island), ('IS_COLLISION_IN_MEMORY', island))
        seti(area, island)
        for var, value in zip((hx, hy, hz, doorx, doory, limit), (*coords, *door, radius)):
            e('SET_VAR_FLOAT', var, value)
        go('start')
        mark('other'+str(island))
    go('dispatch')
    mark('start')
    e('CLEAR_HELP')
    e('PRINT_BIG', 'BATITLE', 4000, 5)
    e('PRINT_BIG', 'BAINTRO', 4000, 6)
    e('PRINT_NOW', 'BASTART', 4000, 1)
    e('SET_WANTED_MULTIPLIER', 0.5)
    e('DISPLAY_ONSCREEN_COUNTER_WITH_STRING', level, 0, 'BALEV')
    mark('round')
    for var in (saved, boarded, count, radio, hint):
        seti(var, 0)
    for i, (ped, blip, status) in enumerate(slots):
        unless('dispatched', ('IS_INT_VAR_GREATER_THAN_NUMBER', level, i))
        gosub('location')
        unless('death', eq(lost, 0))
        unless('dispatch', ('IS_INT_VAR_GREATER_THAN_NUMBER', tries, 0))
        e('CREATE_RANDOM_CHAR', x, y, z, ped)
        e('SET_CHAR_BLEEDING', ped, 1)
        e('SET_CHAR_ONLY_DAMAGED_BY_PLAYER', ped, 1)
        e('SET_CHAR_RUNNING', ped, 1)
        e('CLEAR_CHAR_THREAT_SEARCH', ped)
        e('SET_CHAR_OBJ_WAIT_ON_FOOT', ped)
        e('ADD_BLIP_FOR_CHAR', ped, blip)
        # Packed RGBA avoids the PC muted-green palette on older hosts.
        e('CHANGE_BLIP_COLOUR', blip, 0x00ff00ff)
        seti(status, 1)
        e('ADD_VAL_TO_INT_VAR', count, 1)
    mark('dispatched')
    seti(timer, level)
    e('MULT_INT_VAR_BY_VAL', timer, 14000)
    e('ADD_VAL_TO_INT_VAR', timer, 31000)
    e('DISPLAY_ONSCREEN_TIMER', timer)
    mark('tick')
    e('WAIT', 0)
    unless('wreck', ('!IS_CAR_DEAD', van))
    unless('cancel', ('IS_PLAYER_IN_CAR', player, van))
    e('GET_CONTROLLER_MODE', controller)
    unless('normal', eq(controller, 3))
    unless('released', ('IS_BUTTON_PRESSED', 0, 14))
    go('pressed')
    mark('normal')
    unless('released', ('IS_BUTTON_PRESSED', 0, 19))
    mark('pressed')
    seti(cancel, 1)
    go('monitor')
    mark('released')
    unless('cancel', eq(cancel, 0))
    mark('monitor')
    e('GET_PLAYER_COORDINATES', player, px, py, pz)
    distance(px, py)
    unless('out', ('IS_FLOAT_VAR_GREATER_OR_EQUAL_TO_FLOAT_VAR', limit, spread))
    unless('health', eq(radio, 1))
    e('CLEAR_THIS_PRINT', 'BARANGE')
    seti(radio, 0)
    signal(True)
    go('health')
    mark('out')
    unless('tick', eq(radio, 0))
    seti(radio, 1)
    e('PRINT_NOW', 'BARANGE', 5000, 1)
    signal(False)
    go('tick')
    mark('health')
    e('GET_CAR_HEALTH', van, health)
    unless('checked', ('IS_INT_VAR_GREATER_THAN_NUMBER', boarded, 0),
           ('IS_INT_VAR_GREATER_THAN_INT_VAR', old_health, health))
    seti(damage, old_health)
    e('SUB_INT_VAR_FROM_INT_VAR', damage, health)
    e('MULT_INT_VAR_BY_VAL', damage, 50)
    e('SUB_INT_VAR_FROM_INT_VAR', timer, damage)
    mark('checked')
    seti(old_health, health)
    unless('timeout', ('IS_INT_VAR_GREATER_THAN_NUMBER', timer, 0))
    seti(drop, 0)
    unless('patients', ('IS_INT_VAR_GREATER_THAN_NUMBER', boarded, 0))
    unless('patients', ('LOCATE_STOPPED_PLAYER_IN_CAR_3D', player, hx, hy, hz, 6., 6., 2.5, 1))
    seti(drop, 1)
    mark('patients')
    for i, (ped, blip, status) in enumerate(slots):
        unless('next'+str(i), ('IS_INT_VAR_GREATER_THAN_NUMBER', status, 0))
        seti(current, ped)
        seti(state, status)
        seti(trace, blip)
        gosub('patient')
        seti(status, state)
        unless('death', eq(lost, 0))
        mark('next'+str(i))
    unless('score', eq(boarded, 0), eq(ready, 1))
    e('REMOVE_BLIP', clinic)
    seti(ready, 0)
    mark('score')
    unless('tick', eq(saved, level))
    e('CLEAR_ONSCREEN_TIMER', timer)
    e('REGISTER_AMBULANCE_LEVEL', level)
    seti(score, level)
    e('MULT_INT_VAR_BY_INT_VAR', score, level)
    e('MULT_INT_VAR_BY_VAL', score, 100)
    e('ADD_SCORE', player, score)
    e('PRINT_WITH_NUMBER_BIG', 'REWARD', score, 5000, 6)
    for idx, n in enumerate((5, 10)):
        unless('after'+str(n), eq(level, n))
        unless('after'+str(n), ('!IS_INT_VAR_EQUAL_TO_NUMBER', checkpoint, 15))
        seti(checkpoint, n)
        unless('repeat'+str(n), eq(rewards, idx))
        seti(rewards, idx+1)
        e('PLAYER_MADE_PROGRESS', 1)
        e('ADD_PAGER_MESSAGE', 'BACK'+str(n), 140, 100, 1)
        go('after'+str(n))
        mark('repeat'+str(n))
        e('ADD_PAGER_MESSAGE', 'BACHECK', 140, 100, 1)
        mark('after'+str(n))
    unless('up', eq(level, 15))
    unless('already', ('!IS_INT_VAR_EQUAL_TO_NUMBER', checkpoint, 15))
    e('PLAYER_MADE_PROGRESS', 1)
    seti(checkpoint, 15)
    mark('already')
    e('PRINT_BIG', 'BAWIN', 5000, 5)
    e('PRINT_BIG', 'BASPRNT', 5000, 6)
    e('ADD_PAGER_MESSAGE', 'BAPASS', 140, 100, 1)
    e('PLAY_MISSION_PASSED_TUNE', 1)
    e('SET_PLAYER_NEVER_GETS_TIRED', player, 1)
    seti(extra, 1)
    e('RETURN')
    mark('up')
    e('PRINT_BIG', 'BANEW', 3000, 5)
    e('ADD_VAL_TO_INT_VAR', level, 1)
    go('round')
    for label, key in [('death', 'BADEAD'), ('timeout', 'BATIME'), ('cancel', 'BACANC'),
                       ('wreck', 'BALOST'), ('dispatch', 'BABAD')]:
        mark(label)
        if label == 'cancel':
            seti(extra, 2)
        e('PRINT_NOW', key, 4000, 1)
        e('RETURN')

    # A single state machine is called for each active patient. The vanilla
    # interpreter has no array operand, so the caller copies one record at a time.
    mark('patient')
    unless('alive', ('IS_CHAR_DEAD', current))
    seti(lost, 1)
    e('RETURN')
    mark('alive')
    unless('entering', eq(state, 1))
    unless('return', ('LOCATE_PLAYER_IN_CAR_CHAR_3D', player, current, 10., 10., 2.5, 0))
    e('GET_NUMBER_OF_PASSENGERS', van, seats)
    unless('full', ('IS_INT_VAR_GREATER_THAN_INT_VAR', capacity, seats))
    e('SET_CHAR_OBJ_ENTER_CAR_AS_PASSENGER', current, van)
    seti(state, 2)
    e('RETURN')
    mark('full')
    unless('return', eq(hint, 0))
    e('PRINT_NOW', 'A_FULL', 3000, 1)
    seti(hint, 1)
    e('RETURN')
    mark('entering')
    unless('ride', eq(state, 2))
    unless('retry', ('IS_CHAR_IN_CAR', current, van))
    e('REMOVE_BLIP', trace)
    seti(state, 3)
    e('ADD_VAL_TO_INT_VAR', boarded, 1)
    unless('later', eq(level, 1))
    e('ADD_VAL_TO_INT_VAR', timer, 27000)
    mark('later')
    e('ADD_VAL_TO_INT_VAR', timer, 22000)
    e('PRINT_NOW', 'BAQUICK', 2500, 1)
    unless('return', eq(ready, 0))
    e('ADD_BLIP_FOR_COORD', hx, hy, hz, clinic)
    e('CHANGE_BLIP_COLOUR', clinic, 0x00ff00ff)
    seti(ready, 1)
    e('RETURN')
    mark('retry')
    unless('return', ('!LOCATE_PLAYER_IN_CAR_CHAR_2D', player, current, 25., 25., 0))
    e('SET_CHAR_OBJ_WAIT_ON_FOOT', current)
    seti(state, 1)
    e('RETURN')
    mark('ride')
    unless('unloading', eq(state, 3))
    unless('return', eq(drop, 1))
    e('SET_CHAR_OBJ_LEAVE_CAR', current, van)
    seti(state, 4)
    e('RETURN')
    mark('unloading')
    unless('return', ('!IS_CHAR_IN_ANY_CAR', current))
    e('SET_CHAR_BLEEDING', current, 0)
    e('SET_CHAR_OBJ_GOTO_COORD_ON_FOOT', current, doorx, doory)
    e('MARK_CHAR_AS_NO_LONGER_NEEDED', current)
    e('REGISTER_LIFE_SAVED')
    e('ADD_ONE_OFF_SOUND', 0., 0., 0., 94)
    seti(state, 0)
    seti(hint, 0)
    e('SUB_VAL_FROM_INT_VAR', boarded, 1)
    for var in (lives, saved, saved_run):
        e('ADD_VAL_TO_INT_VAR', var, 1)
    e('ADD_VAL_TO_INT_VAR', timer, 10000)
    e('GET_CAR_HEALTH', van, health)
    e('ADD_VAL_TO_INT_VAR', health, 65)
    unless('repair', ('IS_INT_VAR_GREATER_THAN_NUMBER', health, 1000))
    seti(health, 1000)
    mark('repair')
    e('SET_CAR_HEALTH', van, health)
    for idx, threshold in enumerate((35, 70)):
        label = 'reward'+str(idx)
        unless(label, eq(rewards, idx), ('IS_INT_VAR_GREATER_OR_EQUAL_TO_NUMBER', lives, threshold))
        e('ADD_PAGER_MESSAGE', 'PAGEB'+str(13+idx), 140, 100, 1)
        e('PLAYER_MADE_PROGRESS', 1)
        seti(rewards, idx+1)
        mark(label)
    mark('return')
    e('RETURN')

    mark('location')
    seti(tries, 100)
    mark('sample')
    e('WAIT', 0)
    e('SUB_VAL_FROM_INT_VAR', tries, 1)
    unless('return', ('IS_INT_VAR_GREATER_THAN_NUMBER', tries, 0))
    for island, bounds, *_ in AREAS:
        unless('skipIsland'+str(island), eq(area, island))
        e('GENERATE_RANDOM_FLOAT_IN_RANGE', bounds[0], bounds[1], rx)
        e('GENERATE_RANDOM_FLOAT_IN_RANGE', bounds[2], bounds[3], ry)
        e('GET_CLOSEST_CHAR_NODE', rx, ry, hz, x, y, z)
        unless('sample', ('IS_FLOAT_VAR_GREATER_THAN_NUMBER', x, bounds[0]),
               ('IS_NUMBER_GREATER_THAN_FLOAT_VAR', bounds[1], x),
               ('IS_FLOAT_VAR_GREATER_THAN_NUMBER', y, bounds[2]),
               ('IS_NUMBER_GREATER_THAN_FLOAT_VAR', bounds[3], y))
        mark('skipIsland'+str(island))
    unless('sample', ('IS_FLOAT_VAR_GREATER_THAN_NUMBER', z, -1.))
    distance(x, y)
    unless('sample', ('IS_FLOAT_VAR_GREATER_THAN_NUMBER', spread, 100.),
           ('IS_FLOAT_VAR_GREATER_THAN_FLOAT_VAR', limit, spread))
    for idx, (west, east, south, north) in enumerate(exclusions):
        skip = 'clear'+str(idx)
        unless(skip, ('IS_FLOAT_VAR_GREATER_THAN_NUMBER', x, west),
               ('IS_NUMBER_GREATER_THAN_FLOAT_VAR', east, x),
               ('IS_FLOAT_VAR_GREATER_THAN_NUMBER', y, south),
               ('IS_NUMBER_GREATER_THAN_FLOAT_VAR', north, y))
        go('sample')
        mark(skip)
    for i, (ped, _, status) in enumerate(slots[:-1]):
        unless('return', eq(status, 1))
        unless('neighbor'+str(i), ('IS_CHAR_DEAD', ped))
        seti(lost, 1)
        e('RETURN')
        mark('neighbor'+str(i))
        unless('sample', ('!LOCATE_CHAR_ANY_MEANS_2D', ped, x, y, 25., 25., 0))
    e('RETURN')

    mark('cleanup')
    e('FREEZE_ONSCREEN_TIMER', 0)
    e('CLEAR_ONSCREEN_TIMER', timer)
    e('CLEAR_ONSCREEN_COUNTER', level)
    e('CLEAR_HELP')
    unless('stop', ('!IS_INT_VAR_EQUAL_TO_NUMBER', extra, 1))
    unless('failed', eq(extra, 2))
    e('PRINT_BIG', 'BASTOP', 5000, 5)
    go('summary')
    mark('failed')
    e('PRINT_BIG', 'BAFAIL', 5000, 5)
    mark('summary')
    e('PRINT_WITH_NUMBER_BIG', 'A_SAVES', saved_run, 6000, 6)
    mark('stop')
    unless('clear', eq(ready, 1))
    e('REMOVE_BLIP', clinic)
    mark('clear')
    for i, (ped, blip, status) in enumerate(slots):
        skip = 'gone'+str(i)
        unless(skip, ('IS_INT_VAR_GREATER_THAN_NUMBER', status, 0))
        unless('noBlip'+str(i), ('IS_NUMBER_GREATER_THAN_INT_VAR', 3, status))
        e('REMOVE_BLIP', blip)
        mark('noBlip'+str(i))
        e('REMOVE_CHAR_ELEGANTLY', ped)
        seti(status, 0)
        mark(skip)
    e('SET_WANTED_MULTIPLIER', 1.)
    seti(on_duty, 0)
    seti(busy, 0)
    e('MISSION_HAS_FINISHED')
    e('RETURN')
    return c.finish(156262 - 143822)
