#!/usr/bin/env python3
"""Draw the modgui preview images.

Without modgui:screenshot and modgui:thumbnail the plugin shows up blank in
mod-ui's browser. Sizes copied from Rémy's looper bundle, which works:
screenshot 320x240, thumbnail 128x96.

The picture is a small portrait of the pedal — same colours as style.css, one
lane per effect — so the browser entry looks like the thing you drop on the
pedalboard.
"""
import os
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'mfx.lv2/modgui')

LANES = [("DRIVE", (224, 67, 61)), ("FUZZ", (232, 200, 50)), ("CHORUS", (63, 198, 216)),
         ("DELAY", (79, 207, 98)), ("SOLO", (216, 79, 208)), ("TREM", (240, 240, 240)),
         ("OCTAVE", (91, 140, 255))]


def draw(w, h, detailed):
    img = Image.new("RGB", (w, h), (30, 32, 36))
    d = ImageDraw.Draw(img)
    for y in range(h):                       # the brushed-metal gradient of the face
        t = y / (h - 1)
        v = int(58 - 30 * t)
        d.line([(0, y), (w, y)], fill=(v, v + 2, v + 6))

    pad = max(2, w // 40)
    head = int(h * 0.22)
    # title plate
    d.rounded_rectangle([pad, pad, w - pad, head - pad // 2], radius=pad, fill=(22, 23, 27))
    tw = w // 3
    d.rectangle([pad * 2, pad * 2, pad * 2 + tw, head - pad * 2], fill=(16, 17, 20))
    d.text((pad * 3, pad * 2 + (head - pad * 4) // 3), "MFX", fill=(244, 244, 244))
    # bypass light
    r = max(3, h // 28)
    cx, cy = w - pad * 3 - r, head // 2
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(70, 200, 90), outline=(20, 22, 25))

    foot = int(h * 0.20)
    body = h - head - foot
    lane_h = body // len(LANES)
    for i, (name, col) in enumerate(LANES):
        y0 = head + i * lane_h
        y1 = y0 + lane_h - max(1, lane_h // 8)
        d.rounded_rectangle([pad, y0, w - pad, y1], radius=max(1, pad // 2), fill=(44, 47, 53))
        chip = int(w * 0.20)
        d.rounded_rectangle([pad, y0, pad + chip, y1], radius=max(1, pad // 2), fill=col)
        if detailed:
            d.text((pad + 3, y0 + max(0, (lane_h - 12) // 2)), name[:6], fill=(16, 17, 20))
        # the switch and its led
        sx = pad + chip + pad
        d.rounded_rectangle([sx, y0 + 2, sx + lane_h - 4, y1 - 2], radius=2, fill=(28, 30, 34))
        lr = max(1, lane_h // 6)
        lcx, lcy = sx + (lane_h - 4) // 2, (y0 + y1) // 2
        lit = i in (0, 3)                    # a couple of effects on, so the picture is alive
        d.ellipse([lcx - lr, lcy - lr, lcx + lr, lcy + lr],
                  fill=col if lit else (38, 40, 44))
        # three knobs
        kr = max(2, lane_h // 3)
        for k in range(3):
            kx = int(w * 0.46 + k * (w * 0.17))
            d.ellipse([kx - kr, lcy - kr, kx + kr, lcy + kr], fill=(58, 62, 70), outline=(18, 19, 22))
            d.line([(kx, lcy), (kx, lcy - kr)], fill=col)

    # footswitch
    fr = int(foot * 0.38)
    fcx, fcy = w // 2, h - foot // 2
    d.ellipse([fcx - fr, fcy - fr, fcx + fr, fcy + fr], fill=(120, 126, 136), outline=(20, 22, 25))
    d.ellipse([fcx - fr // 2, fcy - fr // 2, fcx + fr // 2, fcy + fr // 2], fill=(80, 86, 96))
    return img


os.makedirs(OUT, exist_ok=True)
draw(320, 240, True).save(os.path.join(OUT, 'screenshot.png'))
draw(128, 96, False).save(os.path.join(OUT, 'thumbnail.png'))
print('preview: screenshot 320x240, thumbnail 128x96')
