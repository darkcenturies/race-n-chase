"""Build the cut Luigi 2 dock shot inside the existing III PC mission slot."""
import struct

START = 208095
CHECKS = (209816, 210291, 210439, 210635, 211129)
LOW = (1589.1, -641.4, 11.1)
LOW_TARGET = (1588.3, -642.0, 11.3)
HIGH = (1587.8, -651.7, 18.3)
HIGH_TARGET = (1587.5, -651.0, 17.6)


def fixed(*values):
    # The III compiler truncates signed coordinates toward zero.
    return b"".join(struct.pack("<Bh", 6, int(v * 16)) for v in values)


def op(number, *args):
    return struct.pack("<H", number) + b"".join(args)


def global_var(offset):
    return struct.pack("<BH", 2, offset)


def branch(number, target):
    return struct.pack("<HBi", number, 1, START - target)


def cutaway(data):
    """Share five identical vehicle checks to keep every other mission at its original offset."""
    goto, unless, call = 2, 77, 80
    player, seen, running = map(global_var, (528, 6420, 6464))
    off, on, jump_cut = b"\x04\x00", b"\x04\x01", b"\x04\x02"
    check, prepare, choose, cameras, finish = (at + 21 for at in CHECKS)

    def put(at, end, body):
        if len(body) > end - at:
            raise ValueError(f"LUIGI2 block too large at {at}")
        # Any padding is unreachable. Use whole NOPs and a WAIT if odd.
        if (end - at - len(body)) % 2:
            body += struct.pack("<HBh", 1, 5, 0)
        if len(body) > end - at:
            raise ValueError(f"Invalid LUIGI2 padding at {at}")
        data[at:end] = body.ljust(end - at, b"\0")

    # RETURN preserves the condition in re3. A true result means wrecked or
    # upside down and stopped. Branch to failure only after popping the call.
    first = CHECKS[0]
    dead = data[first+4:first+9]
    flipped = data[first+45:first+59]
    wreck_message = data[first+16:first+31]
    flip_message = data[first+66:first+81]
    for at in CHECKS:
        if (data[at+4:at+9] != dead or data[at+45:at+59] != flipped
                or data[at+16:at+31] != wreck_message or data[at+66:at+81] != flip_message):
            raise ValueError(f"Unexpected vehicle check at {at}")
        put(at, at+21, branch(call, check) + branch(unless, at+88) + branch(goto, 211584))
    ret = op(81)
    put(check, first+88, dead + branch(unless, check+29) + wreck_message + ret
        + flipped + branch(unless, check+65) + flip_message + ret)

    # After the first cut, enter the normal attack logic on every loop.
    area = fixed(1535.2, -615.1, 10., 1610.5, -681., 20.)
    put(209904, 209961, op(56, seen, on) + branch(76, 209961)
        + op(87, player, area, off) + branch(unless, 210242) + branch(goto, prepare))
    # Widescreen suppresses the dealer marker and HUD in this engine.
    put(prepare, prepare+67, op(224, player) + branch(unless, prepare+19)
        + op(545, player, on) + op(675, off) + op(272, player)
        + op(503, player, on) + op(436, player, off) + branch(goto, choose))

    def camera(position):
        return op(351, fixed(*position, 0., 0., 0.))

    def point(target):
        return op(352, fixed(*target), jump_cut) + branch(goto, finish)

    # If the player occupies the low camera, use the overhead alternative.
    put(choose, choose+67, op(245, player, fixed(*LOW, 1., 1., 1.), off)
        + branch(unless, cameras) + camera(HIGH) + branch(goto, cameras+40))
    put(cameras, cameras+67, camera(LOW) + point(LOW_TARGET) + point(HIGH_TARGET))
    # Clear the brake latch even if the player exited. Restore control before
    # returning to the existing dealer-death and car-failure checks.
    put(finish, finish+67, op(1, struct.pack("<Bh", 5, 4500))
        + op(545, player, off) + op(675, off) + op(747)
        + op(503, player, off) + op(436, player, on)
        + op(4, seen, on) + op(4, running, on) + branch(goto, 209788))
