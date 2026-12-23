"""Compile the Story car and dock edits against the original III PC script."""
import hashlib
import struct

MANANA_PINK = 127

DEMO = "GTA III Beta"
STORY = DEMO + " Story"
BASE = "e4f809e770418842565c86d133edf88f42c85d61a4825d1322cd70c584d17e96"
MOD = "beta-story-cars"
# The optional Luigi mission port has its own dock layout and paint command.
LUIGI_STORY = "febcf23d1f008274b102710d78441030ee7b8f096cd80060364169376c57bba9"
LUIGI_CAMPUS = "7996728a650bf7c15ff7082774e79b385853f13516aa6ca64a115385dd24147f"
# Only replace a known generated version when upgrading an existing collection.
PINK_STORY = "7e6238279138dbc61b4f181986c59221e188d52793b1e10506e5c9b86705ad32"
PINK_CAMPUS = "6c78b765bfff68ee896298a7e46ea0dd71186e5f17a57974674de53d4d0638ef"
BLUE_STORY = "152291c8b5ec0496be90ad76ab673267357a257751b62aea7d638b04a8e54411"
BLUE_CAMPUS = "bacb97c91f6efae5bd9639ef0a2bfd5dbd9a8e0bd711def798a55afe5c36a68a"
RED_STORY = "eac58acb5f7ff155869eece93310671aae3477e75547cc535d2c7bc776d3bccb"
RED_CAMPUS = "c6167b661d79c84d75dd75066de262bde7e521ec6c103787c30722deab924250"
WAGON = slice(209552, 209577)
WAGON_PAINT = (MANANA_PINK, 1)
LEFT_MODEL = (208290, 209365, 209519, 211754)
PREVIOUS_STORY = {
    "3864511903f2de6913a08f9b254125022f4d5f747d680773cdba09048ff9410c",
    PINK_STORY, BLUE_STORY, RED_STORY,
}
RETIRED = {"loose-vehicle-8ca0afc097eed7a85e5f", "loose-vehicle-8a0e302f39fa161745a0"}
BEAMER = "loose-vehicle-6abd33e045418b58e82c"
REQUIRED = ("loose-vehicle-571f18525be589544f1a",
            "valkyrie-buskers", "beta-gta3d-peds")


def story_script(original):
    """Fixed-size edits to the pinned PC script decoded with tools.scm_gta3."""
    if hashlib.sha256(original).hexdigest() != BASE:
        raise ValueError("Expected the original III PC main.scm")
    data = bytearray(original)
    # INTRO + EIGHT: request, load, create (including recovery), release.
    for command in (116989, 116999, 117028, 191693, 191846, 199657, 199701, 206947):
        if data[command+2:command+4] != bytes((4, 111)):
            raise ValueError(command)
        data[command+3] = 95
    # Replace the Stallion with the Perennial in LUIGI2.
    for command in (208292, 209350, 209552, 211739):
        if data[command+2:command+5] != bytes((5, 129, 0)):
            raise ValueError(command)
        struct.pack_into("<h", data, command+3, 94)

    # The left woman wears the blue dress (female02). Keep the mission's
    # character type 20, globals and objectives. The right woman stays model 39.
    for operand in LEFT_MODEL:
        if data[operand:operand+2] != bytes((4, 40)):
            raise ValueError(operand)
        data[operand+1] = 35

    def coordinates(offset, *values):
        for value in values:
            if data[offset] != 6 or value * 16 != int(value * 16):
                raise ValueError(offset)
            struct.pack_into("<h", data, offset + 1, int(value * 16))
            offset += 3

    # Reconstructed from guard3's 1M_SwshvmtQ. Face the group across the quay
    # between the warehouse and crane. Preserve script ground placement (-100).
    dealer = (1420.25, -879.375)
    coordinates(209447, *dealer)
    coordinates(209464, 1422.375, -879.3125)
    coordinates(209484, 1422.625, -880.1875)
    coordinates(209521, 1422.125, -878.4375)
    for offset in (209506, 209543):
        coordinates(offset, *dealer)
    coordinates(209557, 1417, -879)
    # CREATE_CAR starts facing north (verified in the native Story scene).
    # Encode model 94 as an int8. Its spare byte and the redundant zero
    # heading fit CHANGE_CAR_COLOUR without moving the lock or any branches.
    handle = bytes.fromhex("02 dc 18")
    if data[209552:209554] != b"\xa5\0" or data[209566:209574] != handle + b"\x75\x01" + handle:
        raise ValueError("Unexpected LUIGI2 wagon handle or heading")
    primary, trim = WAGON_PAINT
    create = struct.pack("<HBB", 0x00A5, 4, 94) + data[209557:209569]
    paint = struct.pack("<H3sBBBB", 0x0229, handle, 4, primary, 4, trim)
    data[WAGON] = create + paint
    coordinates(209920, 1452, -864)
    coordinates(209929, 1376, -901)
    # Match the exit objectives and their arrival tests, clear of the crane feet.
    for offset in (211944, 211984):
        coordinates(offset, 1423.75, -891)
    for offset in (212097, 212137):
        coordinates(offset, 1420.75, -891)
    return bytes(data)
