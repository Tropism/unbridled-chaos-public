# Makes the program's icon, src/shell/app.ico: the Julia set of c = -0.8 + 0.156i (the
# "whirlpools") in the Ember colours, the same drawing at every size, with rounded corners.
#
#   python tools/make_icon.py            writes src/shell/app.ico
#   python tools/make_icon.py --sheet F  also saves a picture of every size, to look at
#
# Needs Python with numpy and Pillow. The icon is kept in the repository, so nobody who only
# builds the program needs either: run this only to change the drawing.
import io
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

C = -0.8 + 0.156j
HALF = 1.55        # the picture shows from -HALF to HALF each way
MOST = 500         # goes tried before a point is taken to belong to the set
MASTER = 1024      # the drawing is worked out this many pixels a side, then made smaller
CORNER = 0.21      # the rounded corners' radius, as a share of the side
SIZES = [16, 20, 24, 32, 40, 48, 64, 256]
EMBER = [(0.0, (10, 4, 2)), (0.35, (120, 20, 6)), (0.6, (240, 110, 20)), (0.85, (255, 225, 140)), (1.0, (255, 255, 240))]


def drawing():
    """The whole picture, MASTER pixels a side, as an RGB image."""
    xs = np.linspace(-HALF, HALF, MASTER)
    ys = np.linspace(HALF, -HALF, MASTER)
    z = xs[None, :] + 1j * ys[:, None]
    smooth = np.zeros(z.shape)
    alive = np.ones(z.shape, bool)
    for i in range(MOST):
        z[alive] = z[alive] ** 2 + C
        out = alive & (np.abs(z) > 64)
        smooth[out] = i + 1 - np.log(np.log(np.abs(z[out])) / math.log(64)) / math.log(2)
        alive &= ~out
    v = np.clip(np.log1p(smooth) / math.log1p(MOST), 0, 1)
    at = np.array([s[0] for s in EMBER])
    colours = np.array([s[1] for s in EMBER], float)
    rgb = np.stack([np.interp(v, at, colours[:, k]) for k in range(3)], axis=-1)
    rgb[alive] = (0, 0, 0)  # (the few points that never fly away)
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")


def at_size(master, size):
    """The drawing `size` pixels a side, with its corners rounded off into transparency."""
    # (The smallest sizes by plain averaging, which keeps them from ringing.)
    small = master.resize((size, size), Image.BOX if size <= 32 else Image.LANCZOS)
    big = size * 8
    mask = Image.new("L", (big, big), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, big - 1, big - 1], int(big * CORNER), fill=255)
    out = small.convert("RGBA")
    out.putalpha(mask.resize((size, size), Image.LANCZOS))
    return out


def as_bitmap(image):
    """An icon's picture the old way: a bitmap, bottom row first, and a mask after it."""
    size = image.width
    rgba = np.asarray(image)
    bgra = rgba[::-1, :, [2, 1, 0, 3]].tobytes()
    row = ((size + 31) // 32) * 4
    mask = bytearray()
    for y in range(size - 1, -1, -1):
        bits = bytearray(row)
        for x in range(size):
            if rgba[y, x, 3] == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bits
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(bgra) + len(mask), 0, 0, 0, 0)
    return header + bgra + bytes(mask)


def as_png(image):
    data = io.BytesIO()
    image.save(data, "PNG", optimize=True)
    return data.getvalue()


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "src", "shell", "app.ico")
    master = drawing()
    images = [at_size(master, size) for size in SIZES]
    # (Windows wants the largest as a PNG and reads the rest most surely as bitmaps.)
    parts = [as_png(image) if image.width >= 256 else as_bitmap(image) for image in images]
    offset = 6 + 16 * len(parts)
    data = struct.pack("<HHH", 0, 1, len(parts))
    for image, part in zip(images, parts):
        side = image.width % 256  # (0 stands for 256)
        data += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(part), offset)
        offset += len(part)
    data += b"".join(parts)
    with open(out, "wb") as f:
        f.write(data)
    print(os.path.normpath(out), len(data), "bytes;", ", ".join(str(s) for s in SIZES), "pixels")

    if "--sheet" in sys.argv:
        to = sys.argv[sys.argv.index("--sheet") + 1]
        sheet = Image.new("RGB", (1180, 330), (243, 243, 243))
        ImageDraw.Draw(sheet).rectangle([0, 0, 589, 329], fill=(32, 32, 36))
        for left in (0, 590):
            x = left + 16
            for image in images:
                sheet.paste(image, (x, 300 - image.height), image)
                x += image.width + 14
        sheet.save(to)
        print(to)


if __name__ == "__main__":
    main()
