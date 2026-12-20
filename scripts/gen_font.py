import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FIRST = 0x20
LAST = 0x7E


def load(path, size, weight):
    font = ImageFont.truetype(path, size)
    try:
        font.set_variation_by_axes([weight])
    except OSError:
        pass
    return font


def render(font, ch):
    adv = font.getlength(ch)
    size = font.size
    ox, oy = size, size * 2
    canvas = Image.new("L", (size * 4, size * 3), 0)
    ImageDraw.Draw(canvas).text((ox, oy), ch, font=font, fill=255, anchor="ls")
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


def emit(name, font):
    ascent, descent = font.getmetrics()
    bitmap = bytearray()
    dscs = ["{.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0}"]
    for code in range(FIRST, LAST + 1):
        adv, w, h, ox, oy, data = render(font, chr(code))
        dscs.append(
            f"{{.bitmap_index = {len(bitmap)}, .adv_w = {round(adv * 16)}, "
            f".box_w = {w}, .box_h = {h}, .ofs_x = {ox}, .ofs_y = {oy}}}"
        )
        bitmap += data
    cap = -font.getbbox("H", anchor="ls")[1]
    xh = -font.getbbox("x", anchor="ls")[1]
    rows = [", ".join(f"0x{b:02x}" for b in bitmap[i : i + 16]) for i in range(0, len(bitmap), 16)]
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
        f"static const lv_font_fmt_txt_dsc_t {name}_dsc = {{",
        f"    .glyph_bitmap = {name}_bitmap,",
        f"    .glyph_dsc = {name}_glyphs,",
        f"    .cmaps = {name}_cmaps,",
        "    .kern_dsc = NULL,",
        "    .kern_scale = 0,",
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
    a = p.parse_args()
    text = emit(a.name, load(a.font, a.size, a.weight))
    Path(a.out).write_text(text)


if __name__ == "__main__":
    main()
