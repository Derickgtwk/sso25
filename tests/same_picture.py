"""Do two screenshots of the same window show the same picture? (PNG with 8 bits per channel, or BMP)
    python tests/same_picture.py <expected> <seen>
Small differences are fine (rounding between shaders, a blinking cursor, the clock on the taskbar): it fails
when over 1% of the pixels differ by more than 24 of 255 in a colour. Prints one RESULT line."""
import os
import struct
import sys
import zlib


def png(data):
    pos, packed = 8, b""
    while pos < len(data):
        size, kind = struct.unpack_from(">I4s", data, pos)
        body = data[pos + 8:pos + 8 + size]
        if kind == b"IHDR":
            width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            packed += body
        pos += size + 12
    step = {2: 3, 6: 4}[colour]
    assert depth == 8 and interlace == 0
    raw, stride = zlib.decompress(packed), width * step
    before, rows = bytearray(stride), []
    for y in range(height):
        start = y * (stride + 1)
        method, row = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride) if method else ():
            a = row[i - step] if i >= step else 0
            b = before[i]
            if method == 1:
                p = a
            elif method == 2:
                p = b
            elif method == 3:
                p = (a + b) // 2
            else:
                c = before[i - step] if i >= step else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                p = a if pa <= pb and pa <= pc else b if pb <= pc else c
            row[i] = (row[i] + p) & 255
        rows.append(row)
        before = row
    return width, height, step, rows


def bmp(data):
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    step = struct.unpack_from("<H", data, 28)[0] // 8
    stride = (width * step + 3) & ~3
    rows = [data[offset + y * stride:offset + y * stride + width * step] for y in range(abs(height))]
    return width, abs(height), step, rows if height < 0 else rows[::-1]


def load(path):
    data = open(path, "rb").read()
    return bmp(data) if data[:2] == b"BM" else png(data)


name = "same-picture " + os.path.basename(sys.argv[2])
try:
    w1, h1, s1, r1 = load(sys.argv[1])
    w2, h2, s2, r2 = load(sys.argv[2])
except OSError as e:
    print(f"RESULT {name} FAIL {e}")
    sys.exit(1)
if (w1, h1) != (w2, h2):
    print(f"RESULT {name} FAIL sizes {w1}x{h1} and {w2}x{h2}")
    sys.exit(1)
different = total = worst = 0
for y in range(0, h1, 2):
    for x in range(0, w1, 2):
        d = max(abs(r1[y][x * s1 + c] - r2[y][x * s2 + c]) for c in range(3))
        different += d > 24
        worst = max(worst, d)
        total += 1
share = 100.0 * different / total
print(f"RESULT {name} {'PASS' if share <= 1 else 'FAIL'} {share:.2f}% of the pixels differ (largest difference {worst})")
sys.exit(share > 1)
