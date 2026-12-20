import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, features

FIRST = 0x20
LAST = 0x7E


SUPERSAMPLE = 4
KERN_MIN = 4


def load(path, size, weight):
    if not features.check("raqm"):
        raise SystemExit("gen_font.py: needs Pillow built with libraqm")
    font = ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.RAQM)
    try:
        font.set_variation_by_axes([weight])
    except OSError:
        pass
    return font


class Face:
    def __init__(self, path, size, weight, feats):
        self.size = size
        self.small = load(path, size, weight)
        self.big = load(path, size * SUPERSAMPLE, weight)
        self.feats = feats

    def advance(self, text):
        return self.big.getlength(text, features=self.feats) / SUPERSAMPLE


def render(face, ch):
    adv = face.advance(ch)
    shift = (int(adv + 0.5) - adv) / 2
    size = face.size
    ox, oy = size, size * 2
    big = Image.new("L", (size * 4 * SUPERSAMPLE, size * 3 * SUPERSAMPLE), 0)
    ImageDraw.Draw(big).text(
        ((ox + shift) * SUPERSAMPLE, oy * SUPERSAMPLE),
        ch,
        font=face.big,
        fill=255,
        anchor="ls",
        features=face.feats,
    )
    canvas = big.resize((size * 4, size * 3), Image.Resampling.BOX)
    box = canvas.getbbox()
    if box is None:
        return adv, 0, 0, 0, 0, b""
    left, top, right, bottom = box
    img = canvas.crop(box)
    w, h = right - left, bottom - top
    px = [v >> 4 for v in img.get_flattened_data()]
    if len(px) % 2:
        px.append(0)
    data = bytes((px[i] << 4) | px[i + 1] for i in range(0, len(px), 2))
    return adv, w, h, left - ox, oy - bottom, data


def kern_pairs(face):
    codes = range(FIRST, LAST + 1)
    adv = {c: face.advance(chr(c)) for c in codes}
    pairs = []
    for a in codes:
        for b in codes:
            k = face.advance(chr(a) + chr(b)) - adv[a] - adv[b]
            value = max(-128, min(127, round(k * 16)))
            if abs(value) >= KERN_MIN:
                pairs.append((a - FIRST + 1, b - FIRST + 1, value))
    return pairs


def emit(name, face):
    font = face.small
    ascent, descent = font.getmetrics()
    bitmap = bytearray()
    dscs = ["{.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0}"]
    for code in range(FIRST, LAST + 1):
        adv, w, h, ox, oy, data = render(face, chr(code))
        dscs.append(
            f"{{.bitmap_index = {len(bitmap)}, .adv_w = {round(adv * 16)}, "
            f".box_w = {w}, .box_h = {h}, .ofs_x = {ox}, .ofs_y = {oy}}}"
        )
        bitmap += data
    pairs = kern_pairs(face)
    cap = -font.getbbox("H", anchor="ls")[1]
    xh = -font.getbbox("x", anchor="ls")[1]
    rows = [", ".join(f"0x{b:02x}" for b in bitmap[i : i + 16]) for i in range(0, len(bitmap), 16)]
    ids = [str(v) for a, b, _ in pairs for v in (a, b)]
    vals = [str(v) for _, _, v in pairs]
    kern = [
        f"static const uint8_t {name}_kern_ids[] = {{",
        *(f"    {', '.join(ids[i : i + 16])}," for i in range(0, len(ids), 16)),
        "};",
        "",
        f"static const int8_t {name}_kern_values[] = {{",
        *(f"    {', '.join(vals[i : i + 16])}," for i in range(0, len(vals), 16)),
        "};",
        "",
        f"static const lv_font_fmt_txt_kern_pair_t {name}_kern = {{",
        f"    .glyph_ids = {name}_kern_ids,",
        f"    .values = {name}_kern_values,",
        f"    .pair_cnt = {len(pairs)},",
        "    .glyph_ids_size = 0,",
        "};",
        "",
    ] if pairs else []
    out = [
        "#include <lvgl.h>",
        "",
        f"static LV_ATTRIBUTE_LARGE_CONST const uint8_t {name}_bitmap[] = {{",
        *(f"    {r}," for r in rows),
        "};",
        "",
        f"static const lv_font_fmt_txt_glyph_dsc_t {name}_glyphs[] = {{",
        *(f"    {d}," for d in dscs),
        "};",
        "",
        f"static const lv_font_fmt_txt_cmap_t {name}_cmaps[] = {{",
        f"    {{.range_start = {FIRST}, .range_length = {LAST - FIRST + 1}, .glyph_id_start = 1,",
        "     .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0,",
        "     .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY},",
        "};",
        "",
        *kern,
        f"static const lv_font_fmt_txt_dsc_t {name}_dsc = {{",
        f"    .glyph_bitmap = {name}_bitmap,",
        f"    .glyph_dsc = {name}_glyphs,",
        f"    .cmaps = {name}_cmaps,",
        f"    .kern_dsc = {'&' + name + '_kern' if pairs else 'NULL'},",
        f"    .kern_scale = {16 if pairs else 0},",
        "    .cmap_num = 1,",
        "    .bpp = 4,",
        "    .kern_classes = 0,",
        "    .bitmap_format = 0,",
        "};",
        "",
        f"const lv_font_t {name} = {{",
        "    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,",
        "    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,",
        f"    .line_height = {ascent + descent},",
        f"    .base_line = {descent},",
        "#if LV_VERSION_CHECK(9, 6, 0) || LVGL_VERSION_MAJOR >= 10",
        f"    .cap_height = {cap},",
        f"    .x_height = {xh},",
        "#endif",
        "    .subpx = LV_FONT_SUBPX_NONE,",
        "    .underline_position = -1,",
        "    .underline_thickness = 1,",
        "#if LV_VERSION_CHECK(9, 3, 0)",
        "    .static_bitmap = 1,",
        "#endif",
        f"    .dsc = &{name}_dsc,",
        "    .fallback = NULL,",
        "    .user_data = NULL,",
        "};",
        "",
    ]
    return "\n".join(out)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--font", required=True)
    p.add_argument("--size", type=int, required=True)
    p.add_argument("--weight", type=int, default=400)
    p.add_argument("--name", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--features", default="")
    a = p.parse_args()
    feats = [f for f in a.features.split(",") if f] or None
    text = emit(a.name, Face(a.font, a.size, a.weight, feats))
    Path(a.out).write_text(text)


if __name__ == "__main__":
    main()
