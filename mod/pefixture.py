"""pefixture: a synthetic AMD64 image (no game files, no Windows) that the find_message_calls and actor-resource tests
share: `fixture()` returns its bytes as a bytearray."""
import struct


def fixture():
    data = bytearray(0x1000)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 0x3c, 0x80)
    data[0x80:0x84] = b'PE\0\0'
    struct.pack_into('<HH', data, 0x84, 0x8664, 3)
    struct.pack_into('<H', data, 0x94, 0xf0)
    struct.pack_into('<H', data, 0x98, 0x20b)
    struct.pack_into('<Q', data, 0xb0, 0x140000000)
    struct.pack_into('<I', data, 0x104, 16)
    struct.pack_into('<II', data, 0x110, 0x2000, 40)
    struct.pack_into('<II', data, 0x120, 0x3000, 24)
    for index, (name, rva, raw, flags) in enumerate((
        (b'.text', 0x1000, 0x400, 0x60000020),
        (b'.rdata', 0x2000, 0x800, 0x40000040),
        (b'.pdata', 0x3000, 0xc00, 0x40000040))):
        off = 0x188 + index * 40
        data[off:off+8] = name.ljust(8, b'\0')
        struct.pack_into('<IIII', data, off+8, 0x400, rva, 0x400, raw)
        struct.pack_into('<I', data, off+36, flags)
    struct.pack_into('<IIIII', data, 0x800, 0x2080, 0, 0, 0x2060, 0x20b0)
    data[0x860:0x86b] = b'USER32.dll\0'
    struct.pack_into('<QQQ', data, 0x880, 0x20e0, 0x2100, 0)
    for off, name in ((0x8e0, b'PeekMessageA\0'), (0x900, b'GetMessageA\0')):
        data[off+2:off+2+len(name)] = name
    struct.pack_into('<IIIIII', data, 0xc00, 0x1000, 0x1080, 0x3100, 0x1080, 0x1100, 0x3100)
    data[0x410:0x416] = b'\xff\x15'+struct.pack('<i', 0x20b0-0x1016)
    data[0x420:0x426] = b'\xff\x15'+struct.pack('<i', 0x20b8-0x1026)
    data[0x490:0x497] = b'\x48\x8d\x05'+struct.pack('<i', 0x1000-0x1097)
    return data
