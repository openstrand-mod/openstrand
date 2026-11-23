"""Read-only evidence for bossstate's layout on build 13300582. Usage: bossstate_static.py /path/to/ds.exe.
No game process, game directory writes or third-party Python packages are needed.
"""
import argparse
import hashlib
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    data = args.executable.read_bytes()
    if hashlib.sha256(data).hexdigest() != "9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b":
        raise SystemExit("executable hash differs from build 13300582")
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    count = struct.unpack_from("<H", data, pe + 6)[0]
    optional = struct.unpack_from("<H", data, pe + 20)[0]
    sections = [struct.unpack_from("<IIII", data, pe + 24 + optional + 40*i + 8) for i in range(count)]

    def read(rva, length):
        for _, virtual, size, raw in sections:
            if virtual <= rva and rva + length <= virtual + size:
                return data[raw + rva - virtual:raw + rva - virtual + length]
        raise AssertionError(f"unmapped RVA {rva:x}")

    checks = [
        ("actor transform setter", 0x22f8aa0, "c5 f8 10 02 c5 f8 11 41 28 c5 fb 10 4a 10 c5 fb 11 49 38"),
        ("titan state pointer", 0x2a5ecb4, "48 8b 81 80 08 00 00"),
        ("titan life/full init", 0x2a3f6dd, "c5 fa 11 48 50 c5 fa 11 48 54"),
        ("titan life ratio", 0x2a609ca, "c5 fa 10 40 50 c5 fa 5e 48 54"),
        ("titan part life/full init", 0x2a3f747, "c5 fa 11 44 88 5c c5 fa 11 44 88 60"),
        ("titan raw phase flags", 0x2a5ecca, "44 8b 80 34 01 00 00"),
        ("titan damage branch bit 16", 0x2a26a3a, "f6 80 36 01 00 00 01"),
        ("catcher action id comparison", 0x2a28819, "39 87 60 01 00 00"),
        ("action hash and timer stores", 0x2a6d149, "8b 42 10 41 89 00 41 c7 40 10 00 00 80 bf"),
        ("blood read", 0x2740144, "c5 fa 10 93 c0 00 00 00"),
        ("blood maximum", 0x2740150, "c5 fa 10 83 c4 00 00 00"),
        ("blood write", 0x274019b, "c5 fa 11 83 c0 00 00 00"),
        ("actor prologue pin", 0x2a0db30, "40 53 56 57 41 54 48 81 ec 48 01 00 00 48 8b 05"),
        ("titan update pin", 0x2a5ec50, "4c 8b dc 53 57 48 81 ec 08 06 00 00 c4 c1 78 29"),
        ("catcher damage pin", 0x2a68da0, "40 55 53 41 55 41 56 48 8d ac 24 58 ff ff ff 48"),
    ]
    for label, rva, encoded in checks:
        expected = bytes.fromhex(encoded)
        if read(rva, len(expected)) != expected:
            raise AssertionError(f"{label} differs at RVA {rva:x}")
    print(f"bossstate static: executable hash and {len(checks)} instruction assertions passed")


if __name__ == "__main__":
    main()
