import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host"))

from znc_pendant_host.definition import DEFINITION, versions

HEADER_LEN = 3
ENUMS = {
    "axis": ("axis", "AXIS", True),
    "machine_state": ("machine_state", "MACHINE", "MACHINE_STATE_COUNT"),
    "action": ("action", "ACTION", None),
    "result": ("request_result", "RESULT", None),
    "spindle_dir": ("spindle_dir", "SPINDLE", None),
    "message_kind": ("message_kind", "MESSAGE", None),
    "probe_target": ("probe_target", "PROBE", "PROBE_TARGET_COUNT"),
    "page": ("wire_page", "WIRE_PAGE", True),
}
STRUCTS = {
    "version": "version_state",
    "pendant": "pendant_state",
    "host": "host_state",
    "probe": "probe_settings",
    "message": "message_page",
    "spindle": "spindle_settings",
}
C_TYPES = {
    "u8": "uint8_t", "u16": "uint16_t", "u32": "uint32_t", "s32": "int32_t", "char": "char",
}
WIDTHS = {"u8": 1, "u16": 2, "u32": 4, "s32": 4, "char": 1}

HELPERS = """
static inline void protocol_put(uint8_t* b, uint32_t v, unsigned int size)
{
    for (unsigned int i = 0; i < size; i++) {
        b[i] = (uint8_t)(v >> (8 * i));
    }
}

static inline uint32_t protocol_get(const uint8_t* b, unsigned int size)
{
    uint32_t v = 0;

    for (unsigned int i = 0; i < size; i++) {
        v |= (uint32_t)b[i] << (8 * i);
    }
    return v;
}
"""


def enum(name):
    c_name, prefix, count = ENUMS[name]
    rows = [f"    {prefix}_{k} = {v}," for k, v in DEFINITION.enums[name].items()]
    if count:
        rows.append(f"    {prefix + '_COUNT' if count is True else count},")
    return ["", f"enum {c_name}", "{", *rows, "};"]


def struct_def(name, fields):
    out = ["", f"struct {STRUCTS[name]}", "{"]
    for f in fields:
        array = f"[{f.count}]" if f.count is not None else ""
        out.append(f"    {C_TYPES[f.base]} {f.name}{array};")
    return [*out, "};"]


def put_field(f, at):
    size = WIDTHS[f.base]
    if f.is_bytes:
        return [f"    memcpy(&b[{at}], v->{f.name}, {f.count});"]
    if f.count is None:
        return [f"    protocol_put(&b[{at}], (uint32_t)v->{f.name}, {size});"]
    return [
        f"    protocol_put(&b[{at + i * size}], (uint32_t)v->{f.name}[{i}], {size});"
        for i in range(f.count)
    ]


def get_field(f, at):
    size, c_type = WIDTHS[f.base], C_TYPES[f.base]
    if f.is_bytes:
        return [f"    memcpy(v->{f.name}, &b[{at}], {f.count});"]
    if f.count is None:
        return [f"    v->{f.name} = ({c_type})protocol_get(&b[{at}], {size});"]
    return [
        f"    v->{f.name}[{i}] = ({c_type})protocol_get(&b[{at + i * size}], {size});"
        for i in range(f.count)
    ]


def functions(name, fields, frame):
    puts, gets, at = [], [], HEADER_LEN if frame else 0
    if frame:
        puts = [
            f"    b[0] = WIRE_{name.upper()}_TYPE;",
            "    protocol_put(&b[1], PROTOCOL_VERSION, 2);",
        ]
    for f in fields:
        puts += put_field(f, at)
        gets += get_field(f, at)
        at += f.size
    c_struct = STRUCTS[name]
    return [
        "",
        f"static inline void protocol_put_{name}(uint8_t* b, const struct {c_struct}* v)",
        "{", *puts, "}",
        "",
        f"static inline void protocol_get_{name}(const uint8_t* b, struct {c_struct}* v)",
        "{", *gets, "}",
    ]


def header(protocol):
    d = DEFINITION
    out = [
        "#ifndef ZNC_PROTOCOL_DEF_H_", "#define ZNC_PROTOCOL_DEF_H_", "",
        "#include <stdint.h>", "#include <string.h>", "",
        f"#define PROTOCOL_VERSION {protocol}",
        f"#define WIRE_HEADER_LEN {HEADER_LEN}",
    ]
    out += [f"#define WIRE_{k.upper()} {v}" for k, v in d.link.items() if isinstance(v, int)]
    out += [f"#define WIRE_{k} {v}" for k, v in d.constants.items()]
    out += [
        f"#define JOG_STEP_COUNT {len(d.jog_steps_um)}",
        f"#define JOG_STEPS_UM {{{', '.join(map(str, d.jog_steps_um))}}}",
    ]
    for group, bits in d.flags.items():
        out += [f"#define WIRE_{group.upper()}_{k} 0x{v:02x}" for k, v in bits.items()]
    for name, fields in d.frames.items():
        out += [
            f"#define WIRE_{name.upper()}_TYPE 0x{d.frame_types[name]:02x}",
            f"#define WIRE_{name.upper()}_LEN {HEADER_LEN + sum(f.size for f in fields)}",
        ]
    for name in d.enums:
        out += enum(name)
    for name, fields in [*d.frames.items(), *d.pages.items()]:
        out += struct_def(name, fields)
    out += HELPERS.rstrip("\n").split("\n")
    for name, fields in d.frames.items():
        out += functions(name, fields, True)
    for name, fields in d.pages.items():
        out += functions(name, fields, False)
    return "\n".join([*out, "", "#endif", ""])


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out", type=Path)
    p.add_argument("--protocol", type=int)
    a = p.parse_args()
    protocol = a.protocol
    if protocol is None:
        found = versions()
        protocol = found.protocol
        if protocol == 0:
            print(
                "\n" + "*" * 72 + f"\nWARNING: protocol version unknown: {found.problem}."
                "\nThis firmware will not connect to any host.\n" + "*" * 72 + "\n",
                file=sys.stderr,
            )
    text = header(protocol)
    if not a.out.exists() or a.out.read_text(encoding="utf-8") != text:
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main()
