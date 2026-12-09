#!/usr/bin/env python3
"""Convert the host build's PPM screenshots to PNG (standard library only).

usage: ppm_to_png.py <input_dir> <output_dir> [scale]

scale (default 2) enlarges each pixel to scale x scale so the 320x240 calculator
frames are easier to see on a desktop screen.
"""
import os
import struct
import sys
import zlib


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    # header: P6 <w> <h> <max>\n
    parts = []
    idx = 0
    while len(parts) < 4:
        while data[idx:idx + 1].isspace():
            idx += 1
        if data[idx:idx + 1] == b"#":
            while data[idx:idx + 1] not in (b"\n", b""):
                idx += 1
            continue
        start = idx
        while not data[idx:idx + 1].isspace():
            idx += 1
        parts.append(data[start:idx])
    idx += 1
    if parts[0] != b"P6":
        raise ValueError("%s: not a binary PPM" % path)
    w, h, maxv = int(parts[1]), int(parts[2]), int(parts[3])
    if maxv != 255:
        raise ValueError("%s: unsupported max value %d" % (path, maxv))
    return w, h, data[idx:idx + w * h * 3]


def write_png(path, w, h, rgb, scale):
    rows = []
    for y in range(h):
        row = rgb[y * w * 3:(y + 1) * w * 3]
        if scale > 1:
            row = b"".join(row[x * 3:x * 3 + 3] * scale for x in range(w))
        line = b"\x00" + row
        rows.extend([line] * scale)
    raw = b"".join(rows)

    def chunk(tag, payload):
        c = struct.pack(">I", len(payload)) + tag + payload
        return c + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 1
    src, dst = sys.argv[1], sys.argv[2]
    scale = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    os.makedirs(dst, exist_ok=True)
    n = 0
    for name in sorted(os.listdir(src)):
        if not name.endswith(".ppm"):
            continue
        w, h, rgb = read_ppm(os.path.join(src, name))
        out = os.path.join(dst, name[:-4] + ".png")
        write_png(out, w, h, rgb, scale)
        n += 1
        print("  %s" % out)
    print("%d screenshots converted" % n)
    return 0


if __name__ == "__main__":
    sys.exit(main())
