#!/usr/bin/env python3
"""Builds launcher/assets/openstrand.ico from docs/assets/openstrand-icon.png (the project's own icon).

Usage: make_icon.py [--check]   without arguments writes the .ico; --check exits 1 when the file differs from a rebuild.
Pure standard library (zlib, struct): the PNG is decoded, reduced with a box filter in linear light and stored as one PNG
entry per size, so no image library is needed to build the launcher."""
import struct, sys, zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'docs/assets/openstrand-icon.png'
OUTPUT = ROOT / 'launcher/assets/openstrand.ico'
SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)


def read_png(data):
    """8-bit RGB or RGBA, non-interlaced: (width, height, rows of RGBA bytes)."""
    assert data[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
    pos, idat, header = 8, b'', None
    while pos < len(data):
        n, kind = struct.unpack('>I4s', data[pos:pos + 8]); body = data[pos + 8:pos + 8 + n]; pos += 12 + n
        if kind == b'IHDR': header = struct.unpack('>IIBBBBB', body)
        elif kind == b'IDAT': idat += body
    w, h, depth, color, _, _, interlace = header
    assert depth == 8 and color in (2, 6) and interlace == 0, 'unsupported PNG'
    bpp = 3 if color == 2 else 4
    raw = zlib.decompress(idat); stride = w * bpp; rows = []; prev = bytearray(stride); at = 0
    for _ in range(h):
        kind = raw[at]; line = bytearray(raw[at + 1:at + 1 + stride]); at += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0; b = prev[i]; c = prev[i - bpp] if i >= bpp else 0
            if kind == 1: line[i] = (line[i] + a) & 255
            elif kind == 2: line[i] = (line[i] + b) & 255
            elif kind == 3: line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif kind == 4:
                p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
        rows.append(bytes(line) if bpp == 4 else b''.join(bytes(line[x * 3:x * 3 + 3]) + b'\xff' for x in range(w)))
    return w, h, rows


GAMMA = [((i / 255) ** 2.2) for i in range(256)]


def to_srgb(v):
    return max(0, min(255, round(255 * (max(v, 0.0) ** (1 / 2.2)))))


def reduce(w, h, rows, size):
    """Box filter over premultiplied linear light: each output pixel averages its source block."""
    out = []
    for oy in range(size):
        y0, y1 = oy * h // size, max(oy * h // size + 1, (oy + 1) * h // size)
        line = bytearray()
        for ox in range(size):
            x0, x1 = ox * w // size, max(ox * w // size + 1, (ox + 1) * w // size)
            r = g = b = a = 0.0; n = 0
            for y in range(y0, y1):
                row = rows[y]
                for x in range(x0, x1):
                    p = row[x * 4:x * 4 + 4]; al = p[3] / 255
                    r += GAMMA[p[0]] * al; g += GAMMA[p[1]] * al; b += GAMMA[p[2]] * al; a += al; n += 1
            a /= n
            line += bytes((to_srgb(r / n / a), to_srgb(g / n / a), to_srgb(b / n / a), round(255 * a))) if a > 0 else b'\0\0\0\0'
        out.append(bytes(line))
    return out


def write_png(size, rows):
    def chunk(kind, body): return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
    raw = b''.join(b'\0' + r for r in rows)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')


def build():
    w, h, rows = read_png(SOURCE.read_bytes())
    entries = [(s, write_png(s, reduce(w, h, rows, s))) for s in SIZES]
    head = struct.pack('<HHH', 0, 1, len(entries)); offset = 6 + 16 * len(entries); table = b''; blobs = b''
    for s, png in entries:
        table += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(png), offset + len(blobs)); blobs += png
    return head + table + blobs


if __name__ == '__main__':
    data = build()
    if '--check' in sys.argv:
        sys.exit(0 if OUTPUT.exists() and OUTPUT.read_bytes() == data else 1)
    OUTPUT.write_bytes(data); print(f'{OUTPUT.relative_to(ROOT)}: {len(data)} bytes, sizes {SIZES}')
