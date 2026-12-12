"""Brightness spread of a 24/32-bit BMP: 95th minus 5th percentile of pixel brightness (0-255).
A window that was never drawn is one flat colour (spread near 0). Used by tests/mac_standalone_env.sh."""
import struct, sys

data = open(sys.argv[1], "rb").read()
offset, = struct.unpack_from("<I", data, 10)
width, height = struct.unpack_from("<ii", data, 18)
bpp, = struct.unpack_from("<H", data, 28)
step = bpp // 8
row = (width * step + 3) & ~3
values = []
for y in range(0, abs(height), 4):
    base = offset + y * row
    for x in range(0, width, 4):
        b, g, r = data[base + x * step: base + x * step + 3]
        values.append((r * 3 + g * 6 + b) // 10)
values.sort()
n = len(values)
print(values[n * 95 // 100] - values[n * 5 // 100] if n else 0)
