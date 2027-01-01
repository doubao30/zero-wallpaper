#!/usr/bin/env python3
"""Generate zero wallpaper icon and installer artwork.

Draws the approved mark: three rounded wallpaper cards forming a Z, with a
minimal mountain/sun inside the top card, and the lowercase wordmark
"zero wallpaper" underneath on large sizes.
"""
from __future__ import annotations

import io
import math
import struct
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets"
ASSETS.mkdir(parents=True, exist_ok=True)

FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
FONT_REG = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FONT_CJK = "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc"


def lerp(a, b, t):
    return int(round(a + (b - a) * t))


def rounded_mask(size: int, radius_frac: float = 0.22) -> Image.Image:
    mask = Image.new("L", (size * 2, size * 2), 0)
    d = ImageDraw.Draw(mask)
    r = int(size * 2 * radius_frac)
    d.rounded_rectangle((0, 0, size * 2 - 1, size * 2 - 1), radius=r, fill=255)
    return mask.resize((size, size), Image.LANCZOS)


def vertical_gradient(size: int, top, bottom) -> Image.Image:
    img = Image.new("RGBA", (size, size))
    px = img.load()
    for y in range(size):
        t = y / max(1, size - 1)
        c = tuple(lerp(top[i], bottom[i], t) for i in range(3)) + (255,)
        for x in range(size):
            px[x, y] = c
    return img


def card(size: int, box, radius: int, fill, outline, width: int) -> Image.Image:
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=width)
    return layer


def draw_master(with_text: bool, dark_bg=True) -> Image.Image:
    """Return 1024x1024 master."""
    S = 1024
    base = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    grad = vertical_gradient(S, (12, 15, 20), (25, 30, 38))
    base.paste(grad, (0, 0), rounded_mask(S, 0.225))
    d = ImageDraw.Draw(base)
    # subtle inner rim
    d.rounded_rectangle((3, 3, S - 4, S - 4), radius=int(S * 0.225), outline=(53, 61, 74, 255), width=5)

    white = (248, 250, 252, 255)
    card_fill = (31, 37, 46, 255)
    if with_text:
        top_y, bottom_y, card_h = 120, 592, 205
        diag_center = (512, 457)
    else:
        top_y, bottom_y, card_h = 150, 560, 220
        diag_center = (512, 464)

    bar_w = 552
    bar_x = (S - bar_w) // 2
    # diagonal card first (behind the horizontal cards so joints look joined)
    diag = Image.new("RGBA", (900, 400), (0, 0, 0, 0))
    dd = ImageDraw.Draw(diag)
    dd.rounded_rectangle((150, 120, 750, 280), radius=70, fill=card_fill, outline=white, width=13)
    diag = diag.rotate(37.0, expand=True, resample=Image.BICUBIC)
    base.alpha_composite(diag, (diag_center[0] - diag.width // 2, diag_center[1] - diag.height // 2))
    d = ImageDraw.Draw(base)

    # top card
    top_box = (bar_x, top_y, bar_x + bar_w, top_y + card_h)
    top = card(S, top_box, 56, card_fill, white, 13)
    base.alpha_composite(top)
    d = ImageDraw.Draw(base)
    # mountain line + sun in top card
    x0, y0 = bar_x, top_y
    sun_c = (x0 + bar_w - 118, y0 + 72, 24)
    d.ellipse((sun_c[0] - 24, sun_c[1] - 24, sun_c[0] + 24, sun_c[1] + 24), fill=white)
    pts = [(x0 + 78, y0 + 150), (x0 + 182, y0 + 74), (x0 + 246, y0 + 128), (x0 + 328, y0 + 55), (x0 + 430, y0 + 150)]
    d.line(pts, fill=white, width=13, joint="curve")
    for p in pts:
        d.ellipse((p[0] - 6, p[1] - 6, p[0] + 6, p[1] + 6), fill=white)

    # bottom card
    bottom_box = (bar_x, bottom_y, bar_x + bar_w, bottom_y + card_h)
    base.alpha_composite(card(S, bottom_box, 56, card_fill, white, 13))
    d = ImageDraw.Draw(base)
    # small wallpaper swipe indicator lines on the bottom card
    by = bottom_y + card_h // 2
    for i, w in enumerate((96, 58, 30)):
        cx = bar_x + 118 + sum((96, 58, 30)[:i]) + (18 if i else 0)
        d.rounded_rectangle((cx, by - 7, cx + w, by + 7), radius=7, fill=white if i == 0 else (248, 250, 252, 150))

    if with_text:
        f_zero = ImageFont.truetype(FONT_BOLD, 76)
        f_wall = ImageFont.truetype(FONT_REG, 76)
        zero_text, wall_text = "zero", "wallpaper"
        zb = d.textbbox((0, 0), zero_text, font=f_zero)
        wb = d.textbbox((0, 0), wall_text, font=f_wall)
        zw = zb[2] - zb[0]
        ww = wb[2] - wb[0]
        gap = 26
        total = zw + gap + ww
        tx = (S - total) // 2
        ty = 866
        d.text((tx - zb[0], ty - zb[1]), zero_text, font=f_zero, fill=white)
        d.text((tx + zw + gap - wb[0], ty - wb[1]), wall_text, font=f_wall, fill=white)
    return base


def draw_small(size: int) -> Image.Image:
    """Text-free mark for small icon sizes; fills the canvas."""
    S = 512
    base = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    grad = vertical_gradient(S, (12, 15, 20), (25, 30, 38))
    base.paste(grad, (0, 0), rounded_mask(S, 0.225))
    d = ImageDraw.Draw(base)
    d.rounded_rectangle((2, 2, S - 3, S - 3), radius=int(S * 0.225), outline=(53, 61, 74, 255), width=4)
    white = (248, 250, 252, 255)
    fill = (31, 37, 46, 255)
    diag = Image.new("RGBA", (560, 260), (0, 0, 0, 0))
    dd = ImageDraw.Draw(diag)
    dd.rounded_rectangle((70, 70, 490, 190), radius=48, fill=fill, outline=white, width=10)
    diag = diag.rotate(37.0, expand=True, resample=Image.BICUBIC)
    base.alpha_composite(diag, (S // 2 - diag.width // 2, S // 2 - diag.height // 2 + 2))
    d = ImageDraw.Draw(base)
    bar_x, bar_w, h = 70, 372, 128
    top_y, bottom_y = 60, 324
    d.rounded_rectangle((bar_x, top_y, bar_x + bar_w, top_y + h), radius=38, fill=fill, outline=white, width=10)
    d.rounded_rectangle((bar_x, bottom_y, bar_x + bar_w, bottom_y + h), radius=38, fill=fill, outline=white, width=10)
    # tiny mountain + sun
    sx, sy = bar_x + bar_w - 82, top_y + 42
    d.ellipse((sx - 14, sy - 14, sx + 14, sy + 14), fill=white)
    pts = [(bar_x + 44, top_y + 92), (bar_x + 112, top_y + 44), (bar_x + 156, top_y + 78), (bar_x + 220, top_y + 36), (bar_x + 292, top_y + 92)]
    d.line(pts, fill=white, width=10, joint="curve")
    return base.resize((size, size), Image.LANCZOS)


def write_ico(path: Path, frames: list[Image.Image]):
    pngs = []
    for im in frames:
        buf = io.BytesIO()
        im.save(buf, format="PNG", optimize=True)
        pngs.append((im.size[0], im.size[1], buf.getvalue()))
    header = struct.pack("<HHH", 0, 1, len(pngs))
    offset = 6 + 16 * len(pngs)
    entries = b""
    for w, h, data in pngs:
        entries += struct.pack("<BBBBHHII", 0 if w >= 256 else w, 0 if h >= 256 else h, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    with path.open("wb") as f:
        f.write(header + entries)
        for _, _, data in pngs:
            f.write(data)


def make_ico():
    master_text = draw_master(True)
    master_text.resize((256, 256), Image.LANCZOS).save(ASSETS / "app_icon_256.png")
    master_text.resize((512, 512), Image.LANCZOS).save(ASSETS / "logo_512.png")
    frames = []
    for sz in (16, 24, 32, 48, 64):
        frames.append(draw_small(sz))
    frames.append(master_text.resize((128, 128), Image.LANCZOS))
    frames.append(master_text.resize((256, 256), Image.LANCZOS))
    write_ico(ASSETS / "zero_wallpaper.ico", frames)

    # NSIS MUI sidebar 164x314 (24-bit BMP)
    side = Image.new("RGB", (164, 314), (13, 16, 21))
    sd = ImageDraw.Draw(side)
    # soft panel blocks
    for y in range(0, 314, 4):
        t = y / 313.0
        c = (lerp(12, 23, t), lerp(15, 29, t), lerp(20, 37, t))
        sd.rectangle((0, y, 163, y + 3), fill=c)
    glyph = draw_small(108)
    side.paste(glyph, (28, 64), glyph)
    try:
        f = ImageFont.truetype(FONT_BOLD, 16)
        fb = ImageFont.truetype(FONT_REG, 16)
        txt = "zero wallpaper"
        w = sum(sd.textlength(t, font=(f if i == 0 else fb)) for i, t in enumerate(["zero", " wallpaper"]))
        x = (164 - w) / 2
        sd.text((x, 198), "zero", font=f, fill=(248, 250, 252))
        x += sd.textlength("zero", font=f)
        sd.text((x, 198), " wallpaper", font=fb, fill=(248, 250, 252))
        f2 = ImageFont.truetype(FONT_REG, 9)
        label = "每天一张，高清原图"
        # use a CJK font if available
        try:
            f2 = ImageFont.truetype(FONT_CJK, 10)
        except Exception:
            pass
        w2 = sd.textlength(label, font=f2)
        sd.text(((164 - w2) / 2, 228), label, font=f2, fill=(155, 165, 178))
    except Exception as e:
        print("sidebar text skipped:", e)
    side.save(ASSETS / "installer_sidebar.bmp", format="BMP")


if __name__ == "__main__":
    make_ico()
    print("assets written to", ASSETS)
