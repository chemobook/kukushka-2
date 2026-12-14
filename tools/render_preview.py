#!/usr/bin/env python3
"""Render reference previews of the 240x135 device screens.

These are *documentation* renders produced with the same fonts, colours and
layout constants as firmware/components/kk_ui. They are not screenshots from
the panel; the real device uses LVGL 4bpp rasterisation.

    python3 tools/render_preview.py
"""
from __future__ import annotations

import pathlib

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
FONTS = ROOT / "mockups" / "fonts"
OUT = ROOT / "docs" / "assets"
SCALE = 3

W, H = 240, 135
ACCENT = (0xFF, 0x3B, 0x34)
BG = (0x05, 0x05, 0x05)
TEXT = (0xF2, 0xF2, 0xF2)
MUTED = (0x8F, 0x8F, 0x8F)
LINE = (0x1A, 0x1A, 0x1A)


def font(name: str, size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(str(FONTS / name), size)


def text_width(f: ImageFont.FreeTypeFont, text: str, tracking: float = 0) -> float:
    return sum(f.getlength(ch) for ch in text) + tracking * max(0, len(text) - 1)


def draw_tracked(draw: ImageDraw.ImageDraw, xy, text: str, f, fill, tracking: float = 0):
    x, y = xy
    for ch in text:
        draw.text((x, y), ch, font=f, fill=fill)
        x += f.getlength(ch) + tracking
    return x


def canvas() -> tuple[Image.Image, ImageDraw.ImageDraw]:
    img = Image.new("RGB", (W, H), BG)
    return img, ImageDraw.Draw(img)


def save(img: Image.Image, name: str):
    big = img.resize((W * SCALE, H * SCALE), Image.NEAREST)
    OUT.mkdir(parents=True, exist_ok=True)
    big.save(OUT / name)
    print("wrote", OUT / name)


def clock_screen():
    img, d = canvas()
    small = font("RobotoCondensed-Regular.ttf", 10)
    date_font = font("RobotoCondensed-Regular.ttf", 12)
    big = font("PTSansNarrow-Bold.ttf", 88)

    d.text((8, 4), "KUKUSHKA", font=small, fill=MUTED)
    d.text((W - 8 - small.getlength("WI-FI"), 4), "WI-FI", font=small, fill=MUTED)
    d.rectangle([0, 18, W - 1, 18], fill=LINE)

    t = "23:57"
    tw = text_width(big, t, -3)
    # PIL's y is the ascender top; LVGL's label y is the line-box top.
    top = big.getbbox(t)[1]
    draw_tracked(d, ((W - tw) / 2, 32 - top), t, big, ACCENT, -3)

    d.text((8, 113), "SAT, 12 DEC", font=date_font, fill=MUTED)
    d.text((W - 8 - small.getlength("NEXT 07:30"), 116), "NEXT 07:30", font=small, fill=ACCENT)
    save(img, "clock-240x135.png")


def clock_screen_seconds():
    img, d = canvas()
    small = font("RobotoCondensed-Regular.ttf", 10)
    date_font = font("RobotoCondensed-Regular.ttf", 12)
    big = font("PTSansNarrow-Bold.ttf", 64)

    d.text((8, 4), "KUKUSHKA", font=small, fill=MUTED)
    d.text((W - 8 - small.getlength("AP"), 4), "AP", font=small, fill=MUTED)
    d.rectangle([0, 18, W - 1, 18], fill=LINE)

    t = "23:57:05"
    tw = text_width(big, t, -1.3)
    top = big.getbbox(t)[1]
    draw_tracked(d, ((W - tw) / 2, 38 - top), t, big, ACCENT, -1.3)

    d.text((8, 113), "SAT, 12 DEC", font=date_font, fill=MUTED)
    d.text((W - 8 - small.getlength("NO ALARM"), 116), "NO ALARM", font=small, fill=MUTED)
    save(img, "clock-seconds-240x135.png")


def boot_screen():
    img, d = canvas()
    brand_font = font("PTSansNarrow-Bold.ttf", 33)
    version_font = font("RobotoCondensed-Regular.ttf", 12)
    build_font = font("RobotoCondensed-Regular.ttf", 10)

    brand, gen = "Kukushka", " 2.0"
    w1 = brand_font.getlength(brand)
    w2 = brand_font.getlength(gen)
    x = (W - (w1 + w2)) / 2
    d.text((x, 26), brand, font=brand_font, fill=TEXT)
    d.text((x + w1, 26), gen, font=brand_font, fill=ACCENT)
    d.rectangle([int(x), 66, int(x + w1 + w2) - 1, 67], fill=ACCENT)

    v = "FIRMWARE v2.0.0"
    d.text(((W - version_font.getlength(v)) / 2, 78), v, font=version_font, fill=MUTED)
    b = "BUILD 2026-12-12"
    d.text(((W - build_font.getlength(b)) / 2, 96), b, font=build_font, fill=LINE)
    d.text((8, 118), "STICKS3", font=build_font, fill=LINE)
    save(img, "boot-240x135.png")


def alarm_screen():
    img, d = canvas()
    small = font("RobotoCondensed-Regular.ttf", 10)
    mid = font("RobotoCondensed-Regular.ttf", 12)

    d.text((8, 4), "ALARMS", font=mid, fill=ACCENT)
    d.rectangle([0, 18, W - 1, 18], fill=LINE)

    rows = [("07:30", "MON-FRI  Wake", True), ("09:00", "WEEKEND  Weekend run", False),
            ("18:45", "ONCE  Call home", True)]
    for i, (time, sub, on) in enumerate(rows):
        y = 23 + i * 31
        if i == 0:
            d.rectangle([0, y, W - 1, y + 28], fill=(0x11, 0x11, 0x11))
            d.rectangle([0, y, 1, y + 28], fill=ACCENT)
        d.text((10, y + 3), time, font=mid, fill=ACCENT if on else MUTED)
        d.text((10, y + 17), sub, font=small, fill=MUTED)

    d.text((8, 122), "FRONT: SCROLL", font=small, fill=LINE)
    save(img, "alarms-240x135.png")


if __name__ == "__main__":
    clock_screen()
    clock_screen_seconds()
    boot_screen()
    alarm_screen()
