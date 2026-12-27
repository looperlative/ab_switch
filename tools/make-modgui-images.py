#!/usr/bin/env python3
# Copyright (C) 2026 Robert Amstadt
# SPDX-License-Identifier: GPL-3.0-only
"""Render the screenshot and thumbnail for the pedal.

Writes screenshot-ab-switch.png and thumbnail-ab-switch.png.

The live pedal UI is drawn by the browser from stylesheet-ab-switch.css - these
PNGs are only what mod-ui shows in the plugin browser and the pedalboard
constructor, which cannot run CSS. They are generated rather than hand-drawn so
the geometry below can be kept in step with the stylesheet by editing one place.

If modgui:screenshot / modgui:thumbnail are missing, mod-ui falls back to its own
default pedal image (webserver.py, EffectImage.parse_url_path) - so a stale image
here is a cosmetic bug, never a broken plugin.

    python3 tools/make-modgui-images.py

Needs Pillow on the HOST only; nothing generated here is built or run on device.
"""

import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    sys.exit("Pillow is required: pip install --user Pillow")

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, "modgui")

# Geometry mirrors stylesheet-ab-switch.css. Supersampled and downscaled at the
# end, because PIL has no antialiased primitives.
SS = 4
W, H = 230, 540

# Violet, matching the CSS body gradient stops.
BODY_TOP = (0x5A, 0x3A, 0x80)
BODY_MID = (0x3E, 0x26, 0x60)
BODY_BOT = (0x22, 0x14, 0x38)

SCREW = (0x0E, 0x07, 0x18)
SHADOW = (0x18, 0x0D, 0x28)
PAD_OFF = ((0x2C, 0x1B, 0x46), (0x1A, 0x0F, 0x2C), (0x62, 0x55, 0x76))
PAD_ON = ((0xE6, 0xD2, 0xFF), (0xB1, 0x84, 0xF5), (0x24, 0x12, 0x3C))
LABEL = (0xD0, 0xC6, 0xDC)

# .ab-select: 45px in from each side, top 84, two 85px pads 53px apart.
PAD_X0, PAD_X1 = 45, W - 45
PAD_Y = (84, 84 + 85 + 53)
PAD_H = 85


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def body_gradient(draw, w, h):
    """Vertical three-stop gradient, matching the CSS 0% / 46% / 100% stops."""
    for y in range(h):
        t = y / (h - 1)
        if t < 0.46:
            colour = lerp(BODY_TOP, BODY_MID, t / 0.46)
        else:
            colour = lerp(BODY_MID, BODY_BOT, (t - 0.46) / 0.54)
        draw.line([(0, y), (w, y)], fill=colour)


def rounded_mask(w, h, radius):
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], radius, fill=255)
    return mask


def font(size, bold=False):
    """Best-effort system font. Falls back to PIL's bitmap font, which is ugly
    but keeps the script working on a machine with no DejaVu installed."""
    names = (
        ["DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf"]
        if bold
        else ["DejaVuSans.ttf", "LiberationSans-Regular.ttf"]
    )
    for name in names:
        for root in ("/usr/share/fonts/truetype/dejavu", "/usr/share/fonts/truetype/liberation",
                     "/usr/share/fonts/TTF", "/usr/share/fonts"):
            path = os.path.join(root, name)
            if os.path.exists(path):
                return ImageFont.truetype(path, size)
    try:
        return ImageFont.truetype(names[0], size)
    except OSError:
        return ImageFont.load_default()


def centred(draw, y, text, fnt, fill, w):
    box = draw.textbbox((0, 0), text, font=fnt)
    draw.text(((w - (box[2] - box[0])) / 2 - box[0], y), text, font=fnt, fill=fill)


def pad(img, y, text, colours):
    """One half of the selector: (top colour, bottom colour, letter colour)."""
    top, bottom, letter = colours
    x0, x1 = PAD_X0 * SS, PAD_X1 * SS
    y0, h = y * SS, PAD_H * SS
    face = Image.new("RGB", (x1 - x0, h))
    draw = ImageDraw.Draw(face)
    for i in range(h):
        draw.line([(0, i), (x1 - x0, i)], fill=lerp(top, bottom, i / (h - 1)))
    fnt = font(42 * SS, bold=True)
    box = draw.textbbox((0, 0), text, font=fnt)
    draw.text(((x1 - x0 - box[0] - box[2]) / 2, (h - box[1] - box[3]) / 2),
              text, font=fnt, fill=letter)
    ImageDraw.Draw(img).rounded_rectangle(
        [x0, y0 + 2 * SS, x1, y0 + h + 2 * SS], 10 * SS, fill=SHADOW)
    img.paste(face, (x0, y0), rounded_mask(x1 - x0, h, 10 * SS))


def render(label):
    w, h = W * SS, H * SS
    img = Image.new("RGB", (w, h), BODY_BOT)
    draw = ImageDraw.Draw(img)

    body_gradient(draw, w, h)

    # Corner screws
    for x in (18 * SS, w - 18 * SS):
        for y in (16 * SS, h - 16 * SS):
            draw.ellipse([x - 4 * SS, y - 4 * SS, x + 4 * SS, y + 4 * SS], fill=SCREW)

    # The default state: A selected.
    pad(img, PAD_Y[0], "A", PAD_ON)
    pad(img, PAD_Y[1], "B", PAD_OFF)
    centred(draw, (PAD_Y[0] + PAD_H + 20) * SS, "OUTPUT", font(11 * SS, bold=True), LABEL, w)

    # Brand plate. Unspaced: "LOOPERLATIVE" is twelve characters, and tracking it
    # the way a six-character brand can be would overrun a 230px pedal.
    brand = font(15 * SS, bold=True)
    text = "LOOPERLATIVE"
    box = draw.textbbox((0, 0), text, font=brand)
    tw, th = box[2] - box[0], box[3] - box[1]
    bx, by = (w - tw) / 2, 328 * SS
    draw.rounded_rectangle(
        [bx - 11 * SS, by - 5 * SS, bx + tw + 11 * SS, by + th + 8 * SS],
        9 * SS, outline=(0xAE, 0xA0, 0xC4), width=2 * SS,
    )
    draw.text((bx - box[0], by - box[1]), text, font=brand, fill=(0xD8, 0xCC, 0xE8))

    # Bypass light, lit
    draw.ellipse([w / 2 - 7 * SS, 367 * SS, w / 2 + 7 * SS, 381 * SS], fill=(0xE8, 0x3B, 0x3B))
    draw.ellipse([w / 2 - 3 * SS, 370 * SS, w / 2 + 3 * SS, 376 * SS], fill=(0xFF, 0xB0, 0xB0))

    # Footswitch: CSS puts it at bottom:82px, height 66, so its centre is
    # H - 82 - 33.
    fx, fy, fr = w / 2, (H - 82 - 33) * SS, 33 * SS
    draw.ellipse([fx - fr, fy - fr, fx + fr, fy + fr], fill=(0x16, 0x10, 0x12))
    draw.ellipse([fx - fr + 5 * SS, fy - fr + 4 * SS, fx + fr - 5 * SS, fy + fr - 6 * SS],
                 fill=(0x9E, 0x96, 0x96))
    draw.ellipse([fx - fr + 11 * SS, fy - fr + 9 * SS, fx + fr - 11 * SS, fy + fr - 13 * SS],
                 fill=(0xD6, 0xCE, 0xCE))

    centred(draw, 470 * SS, label, font(20 * SS), (0xF7, 0xF3, 0xEF), w)

    img = img.resize((W, H), Image.LANCZOS)
    img = img.convert("RGBA")
    img.putalpha(rounded_mask(W, H, 16))
    return img


# slug -> the name drawn on the pedal. The slug matches the filenames in
# modgui.ttl; change one, change both.
VARIANTS = (
    ("ab-switch", "Stereo A/B"),
)


def main():
    os.makedirs(OUT, exist_ok=True)

    for slug, label in VARIANTS:
        shot = render(label)

        screenshot = os.path.join(OUT, "screenshot-%s.png" % slug)
        thumbnail = os.path.join(OUT, "thumbnail-%s.png" % slug)

        shot.save(screenshot)
        # 64px tall, same aspect - the size mod-ui's own default thumbnail uses.
        shot.resize((round(W * 64 / H), 64), Image.LANCZOS).save(thumbnail)

        for path in (screenshot, thumbnail):
            print("  wrote %s (%d bytes)"
                  % (os.path.relpath(path, HERE), os.path.getsize(path)))


if __name__ == "__main__":
    main()
