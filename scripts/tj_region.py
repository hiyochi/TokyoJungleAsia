"""Which Tokyo Jungle release a build is for, and US -> region guest address translation.

The port's hand-written guest addresses and the post-lift templates are written for the North
American release (NPUA80523 v1.00). The European (NPEA00275 v1.00) and Asian (NPHA80203 / BCAS20233
v1.00) releases are the same program: same TOC (0x00359220), same .data/.bss layout, the same 7464
function descriptors and the same 18 byte-identical SPU images, but parts of the code and of the
read-only data sit at shifted addresses. With TJ_REGION=EU or TJ_REGION=AS in the environment,
addr() and tr() apply those shifts; with US (the default) they return their input unchanged.

The EU shifts were measured with scripts/region_map.py; the AS table was cross-checked against
all 578 vector-compare records and the hook/OPD addresses verified on the NPHA80203 EBOOT
(SHA-256 3bd39981ea90e504e29276855c3abc8a0dbf697ba4d7d3cd49547c70b44236c3). src/tj_region.h
holds the same table for the C/C++ side. Keep the two in step.
"""
import os
import re

_ALIASES = {"NPUA80523": "US", "NPEA00275": "EU", "NPHA80203": "AS", "BCAS20233": "AS"}
REGION = os.environ.get("TJ_REGION", "US").upper()
REGION = _ALIASES.get(REGION, REGION)
if REGION not in ("US", "EU", "AS"):
    raise SystemExit(f"TJ_REGION must be US, EU or AS, not {REGION!r}")

TITLE_ID = {"US": "NPUA80523", "EU": "NPEA00275", "AS": "NPHA80203"}[REGION]

# (first US address, end US address (exclusive), region address - US address). Addresses outside
# every range are the same in both releases (unless listed in EXACT). The None range is a string
# pool whose entries move by different amounts: no hand-written address may point into it.
EU_SHIFTS = (
    (0x001A1FEC, 0x001CF384, -0x20),
    (0x001CF384, 0x001D3FE4, -0x0C),
    (0x001D3FE4, 0x001ED6E0, +0x08),
    (0x001ED6E0, 0x001ED9C8, -0x0C),
    (0x001ED9C8, 0x001F0848, +0x60),
    (0x001F0848, 0x0029CC60, +0xD0),
    (0x0029CC60, 0x0029D810, None),
    (0x0029D810, 0x002A2878, +0xD0),
    (0x002A2878, 0x00336268, +0x100),
)

AS_SHIFTS = (
    (0x00077A28, 0x000DF7FC, +0x34),
    (0x000DF7FC, 0x0010A92C, -0x98),
    (0x0010A92C, 0x0014F94C, -0x6c),
    (0x0014F94C, 0x00159520, -0x1cc),
    (0x00159520, 0x001A4470, -0x204),
    (0x001A4470, 0x001B3134, -0x258),
    (0x001B3134, 0x001D0F0C, -0x274),
    (0x001D0F0C, 0x001E21F4, -0x200),
    (0x001E21F4, 0x001E83F4, -0x4b0),
    (0x001E83F4, 0x001EC6D4, -0x5b4),
    (0x001EC6D4, 0x001F0598, -0x544),
    (0x001F0598, 0x001F1A98, -0x56c),
    (0x001F1A98, 0x001F8C6C, -0x574),
    (0x001F8C6C, 0x001F8C90, -0x594),
    (0x001F8C90, 0x00208344, -0x574),
    (0x00208344, 0x00228ED4, -0x564),
    (0x00228ED4, 0x00248F90, -0x574),
    (0x00248F90, 0x00257850, -0x570),
    (0x00257850, 0x00260000, -0x59c),
    (0x002AE900, 0x00336268, -0x580),  # 18 embedded SPU images
)

# Addresses inside func_001E7404 (the title/menu state machine), which the EU release rewrote in
# many places: its inside doesn't follow EU_SHIFTS, so each address used there is mapped here.
EU_EXACT = {
    0x001E9190: 0x001E9184,  # loc_ after the main-menu gate compare
    0x001E93E8: 0x001E9358,  # return address of its bl func_0011FF50 (title input poll)
}

# Non-code (TOC/BSS links) and boundary overrides for AS. Checked ahead of AS_SHIFTS.
AS_EXACT = {
    0x003591F8: 0x003591E0,
    0x0035925C: 0x00359244,
    0x003B439C: 0x003B42EC,  # CheckFlipMode30
    0x003B43A0: 0x003B42F0,  # Flip30ModeLimitNum
    0x00BCC1E0: 0x00BCC160,
    0x00BCC308: 0x00BCC288,
    0x00BCC30C: 0x00BCC28C,
    0x00C0410C: 0x00C0408C,  # flip governor mode N (1=60, 2=30)
    0x00C0411C: 0x00C0409C,  # flip governor ahead counter
}

SHIFTS = {"EU": EU_SHIFTS, "AS": AS_SHIFTS}.get(REGION, ())
EXACT = {"EU": EU_EXACT, "AS": AS_EXACT}.get(REGION, {})


def addr(us):
    """The current region's address for a US guest address."""
    if REGION == "US":
        return us
    if us in EXACT:
        return EXACT[us]
    if REGION == "EU" and 0x001E7404 < us < 0x001ED6E0:
        raise ValueError(f"{us:#010x} is inside func_001E7404, which EU rewrote: add it to EU_EXACT")
    for lo, hi, delta in SHIFTS:
        if lo <= us < hi:
            if delta is None:
                raise ValueError(f"{us:#010x} is in the string pool: it has no fixed address")
            return us + delta
    return us


# Addresses as the lifter writes them: 0x00XXXXXX, func_00XXXXXX, loc_00XXXXXX (8 upper-case hex
# digits), or a bare 8-digit key such as "0024DDC0".
_TOKEN = re.compile(r"(?<![0-9A-Za-z_])(0x|func_|loc_)?(00[0-9A-F]{6})(?![0-9A-Za-z_])")


def tr(value):
    """value with every lifter-style address shifted to the current region.

    Works on str, bytes, and lists, tuples, sets and dicts (keys too) of them; anything else is
    returned unchanged. A bare 8-digit token is only taken as an address when it is the whole
    string (dict keys like "0024DDC0"), so numbers inside code text stay as they are."""
    if REGION == "US":
        return value
    if isinstance(value, str):
        if re.fullmatch(r"00[0-9A-F]{6}", value):
            return f"{addr(int(value, 16)):08X}"
        return _TOKEN.sub(lambda m: m.group(0) if not m.group(1)
                          else f"{m.group(1)}{addr(int(m.group(2), 16)):08X}", value)
    if isinstance(value, bytes):
        return tr(value.decode("latin-1")).encode("latin-1")
    if isinstance(value, dict):
        return {tr(k): tr(v) for k, v in value.items()}
    if isinstance(value, (list, tuple, set, frozenset)):
        return type(value)(tr(v) for v in value)
    return value


def tr_module(namespace):
    """Apply tr() to a module's upper-case constants (call once, e.g. tr_module(globals()))."""
    for name, value in list(namespace.items()):
        if name.isupper() and not name.startswith("_"):
            namespace[name] = tr(value)


if __name__ == "__main__":
    # Self-check: python -I scripts/tj_region.py (with TJ_REGION=EU / AS to test the shifts).
    assert addr(0x00010200) == 0x00010200
    if REGION == "EU":
        assert addr(0x0024DDC0) == 0x0024DE90
        assert addr(0x001AC41C) == 0x001AC3FC
        assert tr("ctx->lr = 0x001F0EBC; func_0017C0E4(ctx);") == "ctx->lr = 0x001F0F8C; func_0017C0E4(ctx);"
        assert tr({"0024DDC0": 1}) == {"0024DE90": 1}
        assert tr(b"goto loc_0025CA88;") == b"goto loc_0025CB58;"
        assert tr("x = 0x200000; y = 0x002B8900;") == "x = 0x200000; y = 0x002B8A00;"
    elif REGION == "AS":
        assert addr(0x0024DDC0) == 0x0024D850
        assert addr(0x001E93E8) == 0x001E8E34
        assert addr(0x0025FD20) == 0x0025F784
        assert addr(0x003B439C) == 0x003B42EC
        assert addr(0x003B43A0) == 0x003B42F0
        assert addr(0x00C0410C) == 0x00C0408C
        assert addr(0x00C0411C) == 0x00C0409C
        assert tr("ctx->lr = 0x001E93E8; func_0011FF50(ctx);") == "ctx->lr = 0x001E8E34; func_0011FEE4(ctx);"
        assert tr({"001C0540": 1}) == {"001C02CC": 1}
    print(f"tj_region self-check OK ({REGION}, {TITLE_ID})")
