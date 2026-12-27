"""Assemble fixed-size, independently switchable edits for the III PC Story script."""
import base64
import struct
from hashlib import sha256
from xml.etree import ElementTree as ET

from tools.scm_gta3 import decode

BASE = "e4f809e770418842565c86d133edf88f42c85d61a4825d1322cd70c584d17e96"


class Global(int):
    """Byte offset in the SCM save's global variable area."""


class Code:
    def __init__(self, commands, origin=0):
        self.ops = {name: (code, args) for code, (name, args) in commands.items()}
        self.origin = origin
        self.labels = {}
        self.refs = []
        self.data = bytearray()

    def mark(self, name):
        if name in self.labels:
            raise ValueError(name)
        self.labels[name] = len(self.data)

    def emit(self, op, *args):
        number, types = self.ops[op.lstrip('!')]
        if len(args) != len(types) - types.count("ARGUMENTS"):
            raise ValueError((op, args, types))
        self.data.extend(struct.pack('<H', number | (0x8000 if op.startswith('!') else 0)))
        for typ, value in zip(types, args):
            if typ == 'ARGTYPE_LABEL':
                if isinstance(value, str):
                    self.refs.append((len(self.data) + 1, value))
                    value = 0
                self.data.extend(struct.pack('<Bi', 1, value))
            elif typ == 'ARGTYPE_STRING':
                if not 1 <= len(value) <= 7:
                    raise ValueError(value)
                self.data.extend(value.encode('ascii').ljust(8, b'\0'))
            elif isinstance(value, Global):
                self.data.extend(struct.pack('<BH', 2, value))
            elif isinstance(value, float):
                self.data.extend(struct.pack('<Bh', 6, round(16 * value)))
            elif -128 <= value < 128:
                self.data.extend(struct.pack('<Bb', 4, value))
            elif -32768 <= value < 32768:
                self.data.extend(struct.pack('<Bh', 5, value))
            else:
                self.data.extend(struct.pack('<Bi', 1, value))
        if 'ARGUMENTS' in types:
            self.data.append(0)

    def unless(self, label, *tests):
        self.emit('ANDOR', len(tests) - 1)
        for test in tests:
            self.emit(*test)
        self.emit('GOTO_IF_FALSE', label)

    def finish(self, size):
        for at, label in self.refs:
            offset = self.labels[label]
            struct.pack_into('<i', self.data, at, self.origin + offset if self.origin else -offset)
        remaining = size - len(self.data)
        if remaining < 0 or remaining in (1, 3):
            raise ValueError(f'SCM block {self.origin} has {remaining} bytes spare')
        if remaining % 2:
            self.data.extend(struct.pack('<HBh', 1, 5, 0))  # unreachable WAIT 0
        return bytes(self.data).ljust(size, b'\0')


# Leave the four wait instructions, their saved resume addresses and the actual
# job triggers intact. Factor the identical time checks into one shared subroutine.
def marty(commands):
    starts = [39817, 40214, 40611, 41008]
    hours, blip, page, end = [start + 44 for start in starts]
    phone, marker, hour = Global(1204), Global(896), Global(260)
    patches = []
    for start in starts:
        c = Code(commands, start + 30)
        e = c.emit
        e('GOSUB', hours)
        e('GOTO', start + 110)
        if start + 44 == hours:
            e('GOSUB', blip)
            e('GET_TIME_OF_DAY', hour, Global(264))
            c.unless('closed', ('IS_INT_VAR_EQUAL_TO_NUMBER', Global(828), 0),
                     ('IS_INT_VAR_GREATER_OR_EQUAL_TO_NUMBER', hour, 9),
                     ('IS_NUMBER_GREATER_THAN_INT_VAR', 19, hour))
            e('TURN_PHONE_ON', phone)
            e('RETURN')
            c.mark('closed')
            e('TURN_PHONE_OFF', phone)
            e('RETURN')
        elif start + 44 == blip:
            c.unless('done', ('IS_INT_VAR_EQUAL_TO_NUMBER', marker, 0))
            e('ADD_SPRITE_BLIP_FOR_CONTACT_POINT', 1224.5625, -840.25, -100., 5, marker)
            e('CHANGE_BLIP_DISPLAY', marker, 2)
            c.mark('done')
            e('RETURN')
        elif start + 44 == page:
            # Only the successful LUIGI3 branch starts here. The waiting script
            # loops at its original address, including after loading a save.
            e('ADD_PAGER_MESSAGE', 'MEAT1_A', 140, 2, 0)
            e('GOTO', starts[0])
        else:
            e('TURN_PHONE_OFF', phone)
            c.unless('done', ('!IS_INT_VAR_EQUAL_TO_NUMBER', marker, 0))
            e('REMOVE_BLIP', marker)
            e('SET_VAR_INT', marker, 0)
            c.mark('done')
            e('TERMINATE_THIS_SCRIPT')
        patches.append((start + 30, c.finish(80)))
    c = Code(commands)
    c.emit('GOTO', end)
    patches.append((41031, c.finish(7)))
    c = Code(commands)
    c.emit('START_NEW_SCRIPT', page)
    patches.append((217969, c.finish(8)))
    return patches


def edits(original, changes):
    root = ET.Element('story')
    last = 0
    for start, data in sorted(changes):
        before = original[start:start + len(data)]
        if start < last or len(before) != len(data):
            raise ValueError("Overlapping or truncated Story change")
        ET.SubElement(root, 'block', offset=str(start), sha256=sha256(before).hexdigest()).text = base64.b64encode(data).decode('ascii')
        last = start + len(data)
    return ET.tostring(root, encoding='utf-8')


def messages(strings):
    keys, values = bytearray(), bytearray()
    for key, text in sorted(strings.items()):
        if not 1 <= len(key) <= 7:
            raise ValueError(key)
        keys.extend(struct.pack('<I8s', len(values), key.encode('ascii')))
        values.extend((text + '\0').encode('utf-16le'))
    return b'TKEY' + struct.pack('<I', len(keys)) + keys + b'TDAT' + struct.pack('<I', len(values)) + values


def compile_jobs(original, commands):
    from tools.open_beta.beta_ambulance import ambulance
    if sha256(original).hexdigest() != BASE:
        raise ValueError('Expected the original III PC script')
    head, parts = decode(original, commands)
    # Derive only the exclusion rectangle coordinates from the local game.
    old = {cmd['at']: cmd for cmd in parts[12]['commands']}
    exclusions = [[old[at+delta]['args'][column]['value']
                   for delta, column in ((4, 1), (12, 0), (20, 1), (28, 0))]
                  for at in range(146463, 147263, 50)]
    if any(arg['type'] == 2 and (arg['value'] == 896 or
           (s['index'] != 11 and 5100 <= arg['value'] <= 5460))
           for s in parts for cmd in s['commands'] for arg in cmd['args']):
        raise ValueError('The selected script uses reserved globals')
    patches = {'beta-marty': marty(commands),
               'beta-paramedic': [(143822, ambulance(commands, exclusions))]}
    # Each hideout uses the same two gates. Accept either checkpoint rewards
    # or existing lifetime unlocks through the original reward-stage global.
    for hideout in (95112, 96008, 96904):
        for index in (0, 1):
            gate = Code(commands)
            gate.emit('IS_INT_VAR_GREATER_THAN_NUMBER', Global(4316), index)
            patches['beta-paramedic'].append((hideout + index * 36, gate.finish(7)))
    checked = bytearray(original)
    for group in patches.values():
        for offset, data in group:
            checked[offset:offset+len(data)] = data
    # Decoding verifies that all branches still hit instruction boundaries.
    if len(checked) != len(original) or decode(checked, commands)[0] != head:
        raise ValueError('Story script moved')
    return patches
