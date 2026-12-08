"""Small game-free DSR1 encoder for the together smoke (docs/ROUTES.md).

Points use core axes x, y-up, z. No game state or mod test modules imported.
"""
import zlib
ALPHABET = '0123456789ABCDEFGHJKMNPQRSTVWXYZ'


def varint(value):
    result = bytearray()
    while True:
        byte = value & 0x7f; value >>= 7
        result.append(byte | (0x80 if value else 0))
        if not value: return result


def challenge(name, points):
    encoded = name.encode('ascii')
    if not 1 <= len(encoded) <= 48 or not 2 <= len(points) <= 1024:
        raise ValueError('invalid challenge name or point count')
    data = bytearray([1, 0, 10, 10, 10, 5, 0, 0, 0, len(encoded)]) + encoded + bytes([0])
    start = [round(v * 10) for v in points[0]]
    for value in start: data += value.to_bytes(4, 'little', signed=True)
    data += len(points).to_bytes(2, 'little')
    origin = [v / 10 for v in start]; previous = [0, 0, 0]
    for x, y, z in points[1:]:
        cell = [round((x - origin[0]) / .25), round((z - origin[2]) / .25), round((y - origin[1]) / .5)]
        for value, before in zip(cell, previous):
            delta = value - before; data += varint(2 * delta if delta >= 0 else -2 * delta - 1)
        previous = cell
    data += zlib.crc32(data).to_bytes(4, 'little')
    bits = ''.join(f'{byte:08b}' for byte in data); bits += '0' * (-len(bits) % 5)
    text = ''.join(ALPHABET[int(bits[i:i + 5], 2)] for i in range(0, len(bits), 5))
    return 'DSR1-' + '-'.join(text[i:i + 5] for i in range(0, len(text), 5))
