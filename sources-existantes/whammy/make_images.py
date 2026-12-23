#!/usr/bin/env python3
"""Draws the modgui images for Stage Whammy.

Sizes are not a matter of taste: mod-ui's own main.css caps the thumbnail
at 256x64 in both places it is shown (the plugin carousel at the bottom
of the pedalboard, and the cloud plugin list). Anything taller is scaled
down and comes out unreadable, which is why the thumbnail is drawn as a
wide name plate rather than a shrunken pedal.

The screenshot has no cap - plugin-info shows it at its natural size - so
it is drawn at the pedal's real dimensions, 372x396.
"""
from PIL import Image, ImageDraw, ImageFont

F = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
def font(sz, style=""):
    return ImageFont.truetype(F % style, sz)

SLATE  = [(61, 69, 83), (51, 59, 72), (38, 44, 54), (29, 34, 43), (23, 27, 34)]
AMBER  = (240, 166, 60)
BLUE   = (90, 169, 230)
TEXT   = (238, 242, 248)
DIM    = (140, 151, 168)
DARK   = (16, 20, 27)


def ramp(dr, box, stops, angle_x=0.42):
    """Five stop diagonal ramp, the way the MOD enclosures are lit."""
    x0, y0, x1, y1 = box
    h = y1 - y0
    w = x1 - x0
    span = h + w * angle_x
    for i in range(int(span)):
        t = i / max(span - 1, 1)
        seg = t * (len(stops) - 1)
        k = min(int(seg), len(stops) - 2)
        f = seg - k
        c = tuple(int(stops[k][j] + (stops[k + 1][j] - stops[k][j]) * f)
                  for j in range(3))
        y = y0 + i
        dr.line([(x0, y), (x1, y - int(w * angle_x))], fill=c)


def rounded_panel(size, radius):
    img = Image.new("RGBA", size, (0, 0, 0, 0))
    body = Image.new("RGB", size, SLATE[2])
    ramp(ImageDraw.Draw(body), (0, 0, size[0], size[1] + int(size[0] * 0.42)), SLATE)
    mask = Image.new("L", size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, size[0] - 1, size[1] - 1],
                                           radius=radius, fill=255)
    img.paste(body, (0, 0), mask)
    dr = ImageDraw.Draw(img)
    dr.rounded_rectangle([0, 0, size[0] - 1, size[1] - 1], radius=radius,
                         outline=DARK, width=1)
    dr.line([(radius, 1), (size[0] - radius, 1)], fill=(255, 255, 255, 40))
    return img, dr


def meter(dr, x0, y0, w, h, pos, radius=None):
    """The bend meter: rest at mid, amber to the right, blue to the left."""
    r = radius if radius is not None else h // 2
    dr.rounded_rectangle([x0, y0, x0 + w, y0 + h], radius=r, fill=DARK)
    mid = x0 + w // 2
    if pos >= 0:
        dr.rounded_rectangle([mid, y0 + 2, mid + int(w / 2 * pos), y0 + h - 2],
                             radius=max(r - 2, 1), fill=AMBER)
    else:
        dr.rounded_rectangle([mid + int(w / 2 * pos), y0 + 2, mid, y0 + h - 2],
                             radius=max(r - 2, 1), fill=BLUE)
    dr.line([(mid, y0 + 1), (mid, y0 + h - 1)], fill=(255, 255, 255, 90))
    nx = mid + int(w / 2 * pos)
    dr.line([(nx, y0), (nx, y0 + h)], fill=(255, 255, 255), width=2)


def knob(dr, cx, cy, r, tint=AMBER):
    dr.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(48, 55, 64), outline=DARK)
    dr.ellipse([cx - r + 2, cy - r + 2, cx + r - 3, cy + r - 3], fill=(74, 83, 95))
    dr.line([(cx - r * 0.45, cy - r * 0.45), (cx, cy)], fill=tint, width=3)


# ----------------------------------------------------------- thumbnail --
def build_thumbnail(path):
    W, H = 256, 64
    img, dr = rounded_panel((W, H), 8)
    dr.text((14, 12), "REMY", font=font(9, "-Bold"), fill=AMBER)
    dr.text((14, 25), "STAGE", font=font(15), fill=TEXT)
    dr.text((14, 42), "WHAMMY", font=font(15), fill=TEXT)
    meter(dr, 108, 26, 132, 11, 0.55)
    dr.text((108, 12), "LOW", font=font(8), fill=BLUE)
    dr.text((222, 12), "HIGH", font=font(8), fill=AMBER)
    dr.text((108, 43), "PITCH BEND", font=font(8), fill=DIM)
    img.save(path)
    return img.size


# ---------------------------------------------------------- screenshot --
def build_screenshot(path):
    W, H = 372, 396
    img, dr = rounded_panel((W, H), 16)

    # translucent shapes go on their own layer: ImageDraw REPLACES pixels
    # instead of blending them, so an rgba fill drawn straight on the
    # image comes out flat white
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)

    dr.text((18, 14), "REMY", font=font(10, "-Bold"), fill=AMBER)
    dr.text((60, 12), "STAGE WHAMMY", font=font(14), fill=TEXT)
    dr.text((330, 15), "B13", font=font(8), fill=(92, 102, 117))
    dr.line([(18, 36), (W - 18, 36)], fill=(58, 66, 79))

    dr.text((18, 48), "LOW", font=font(8), fill=BLUE)
    dr.text((178, 48), "0", font=font(8), fill=DIM)
    dr.text((320, 48), "HIGH", font=font(8), fill=AMBER)
    meter(dr, 18, 61, W - 36, 16, 0.0)
    dr.text((166, 82), "+0.00", font=font(9), fill=DIM)

    for i, (name, tint, top) in enumerate((("UP", AMBER, 100), ("DOWN", BLUE, 202))):
        od.rounded_rectangle([18, top, W - 18, top + 92], radius=10,
                             fill=(255, 255, 255, 16))
        dr.rectangle([18, top, 21, top + 92], fill=tint)
        dr.text((30, top + 8), name, font=font(8), fill=tint)
        for j, lab in enumerate(("RISE", "FALL")):
            cx = 52 + j * 70
            knob(dr, cx, top + 42, 17, tint)
            dr.text((cx - 12, top + 64), lab, font=font(8), fill=DIM)
            dr.text((cx - 22, top + 76), "300.00 ms", font=font(8), fill=TEXT)
        dr.rounded_rectangle([196, top + 26, 288, top + 52], radius=6,
                             fill=(44, 51, 61), outline=(96, 104, 118))
        dr.text((228, top + 33), "1 OCT", font=font(10), fill=TEXT)
        dr.text((228, top + 58), "RANGE", font=font(8), fill=DIM)

    for j, lab in enumerate(("TIME", "DRY")):
        cx = 46 + j * 62
        knob(dr, cx, 328, 14, (200, 208, 220))
        dr.text((cx - 12, 348), lab, font=font(8), fill=DIM)
    dr.rounded_rectangle([160, 314, 252, 340], radius=6,
                         fill=(44, 51, 61), outline=(96, 104, 118))
    dr.text((188, 321), "HIGH", font=font(10), fill=TEXT)
    dr.text((186, 346), "ARMED", font=font(8), fill=DIM)
    dr.ellipse([320, 320, 332, 332], fill=(42, 48, 56), outline=DARK)
    dr.text((318, 338), "ON", font=font(8), fill=DIM)

    img.alpha_composite(ov)
    # the lane accent bars and labels are redrawn on top of the overlay
    dr = ImageDraw.Draw(img)
    for name, tint, top in (("UP", AMBER, 100), ("DOWN", BLUE, 202)):
        dr.rectangle([18, top, 21, top + 92], fill=tint)
        dr.text((30, top + 8), name, font=font(8), fill=tint)

    img.save(path)
    return img.size


if __name__ == "__main__":
    import sys
    d = sys.argv[1] if len(sys.argv) > 1 else "stage-whammy.lv2/modgui"
    print("thumbnail ", build_thumbnail(d + "/thumbnail.png"), "(cap mod-ui: 256x64)")
    print("screenshot", build_screenshot(d + "/screenshot.png"))
