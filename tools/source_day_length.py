"""Apply the owner's 30-minute GTA 2000 day without changing simulation speed."""
from pathlib import PurePosixPath

# 30 real minutes / (24 * 60 game minutes), in milliseconds.
MILLISECONDS_PER_GAME_MINUTE = 1250


def patch_day_length(name, source):
    if name == 'Game.cpp':
        old = 'CClock::Initialise(1000);'
        if source.count(old) != 2:
            raise ValueError('Pinned new-game/restart clock initialization changed')
        source = source.replace(old, f'CClock::Initialise({MILLISECONDS_PER_GAME_MINUTE});')
    elif name in ('GenericGameStorage.cpp', 'MemoryCard.cpp'):
        old = '\tReadDataFromBufferPointer(buf, CClock::ms_nMillisecondsPerGameMinute);'
        if source.count(old) != 1:
            raise ValueError('Pinned save clock field changed: ' + name)
        # Consume the old field normally, retaining the save layout and cursor.
        # Then enforce campaign speed instead of inheriting a saved 24-minute day.
        source = source.replace(old, old +
            f'\n\tCClock::ms_nMillisecondsPerGameMinute = {MILLISECONDS_PER_GAME_MINUTE}; // GTA 2000: 30-minute day.')
    return source


def patch(files):
    for path, data in tuple(files.items()):
        name = PurePosixPath(path).name
        if name in ('Game.cpp', 'GenericGameStorage.cpp', 'MemoryCard.cpp'):
            files[path] = patch_day_length(name, data.decode('latin1')).encode('latin1')
