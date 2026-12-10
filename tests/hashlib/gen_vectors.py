#!/usr/bin/env python3
"""Expected values for tests/hashlib/HashLibTest.cpp, except the pinned TTH ones.

Usage:
    python3 -I tests/hashlib/gen_vectors.py           print the generated table rows
    python3 -I tests/hashlib/gen_vectors.py --check   compare them with HashLibTest.cpp

SHA1 and MD5 come from hashlib. MD4 is the pure-Python RFC 1320 below, checked
against the RFC's own suite before anything is printed. ED2K follows
HashLib/ED2K.cpp: MD4 of the whole input below one part, otherwise MD4 of the
concatenated part digests, with one extra MD4("") digest when the size is a
non-zero multiple of the part size.
"""

import hashlib
import os
import struct
import sys
from functools import lru_cache

ED2K_PART_SIZE = 9500 * 1024
BEGIN = "// BEGIN GENERATED (tests/hashlib/gen_vectors.py)"
END = "// END GENERATED"


def md4(data):
    s = (
        (3, 7, 11, 19) * 4,
        (3, 5, 9, 13) * 4,
        (3, 9, 11, 15) * 4,
    )
    order2 = (0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15)
    order3 = (0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15)
    mask = 0xFFFFFFFF

    def rol(x, n):
        return ((x << n) | (x >> (32 - n))) & mask

    n = len(data)
    data = data + b"\x80" + b"\x00" * ((55 - n) % 64) + struct.pack("<Q", n * 8)
    a0, b0, c0, d0 = 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476
    for off in range(0, len(data), 64):
        x = struct.unpack_from("<16I", data, off)
        a, b, c, d = a0, b0, c0, d0
        for i in range(16):
            f = (b & c) | (~b & d)
            a, b, c, d = d, rol((a + f + x[i]) & mask, s[0][i]), b, c
        for i in range(16):
            g = (b & c) | (b & d) | (c & d)
            a, b, c, d = d, rol((a + g + x[order2[i]] + 0x5A827999) & mask, s[1][i]), b, c
        for i in range(16):
            h = b ^ c ^ d
            a, b, c, d = d, rol((a + h + x[order3[i]] + 0x6ED9EBA1) & mask, s[2][i]), b, c
        a0, b0, c0, d0 = (a0 + a) & mask, (b0 + b) & mask, (c0 + c) & mask, (d0 + d) & mask
    return struct.pack("<4I", a0, b0, c0, d0)


RFC_SUITE = (
    ("", "31d6cfe0d16ae931b73c59d7e0c089c0"),
    ("a", "bde52cb31de33e46245e05fbdbd6fb24"),
    ("abc", "a448017aaf21d8525fc10ae87aa6729d"),
    ("message digest", "d9130a8164549fe818874806e1c7014b"),
    ("abcdefghijklmnopqrstuvwxyz", "d79e1c308aa5bbcdeea8ed63df412da9"),
    ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789",
     "043f8582f241db351ce627e153e7f0e4"),
    ("1234567890" * 8, "e33b4ddc9c38f2199c3e7b164fcc0536"),
)

for _text, _hex in RFC_SUITE:
    if md4(_text.encode()).hex() != _hex:
        sys.exit("MD4 does not match RFC 1320 A.5: %r" % _text)

# An input is ("lit", text), ("rep", byte, count) or ("pat", count).
# Pattern byte i is i % 251.
_PATTERN_PERIOD = bytes(range(251))


def input_size(inp):
    return len(inp[1]) if inp[0] == "lit" else inp[-1]


def input_bytes(inp, start, length):
    kind = inp[0]
    if kind == "lit":
        return inp[1].encode()[start:start + length]
    if kind == "rep":
        return bytes([inp[1]]) * length
    first = start % 251
    block = _PATTERN_PERIOD * ((first + length) // 251 + 1)
    return block[first:first + length]


@lru_cache(maxsize=None)
def _part_digest(inp, start, length):
    return md4(input_bytes(inp, start, length))


def part_digest(inp, start, length):
    # Slices of a pattern do not depend on its total length, so inputs that
    # share a prefix share the cached digests.
    return _part_digest(("pat", 0) if inp[0] == "pat" else inp, start, length)


def ed2k(inp):
    size = input_size(inp)
    if size < ED2K_PART_SIZE:
        return md4(input_bytes(inp, 0, size)).hex()
    digests = [part_digest(inp, off, min(ED2K_PART_SIZE, size - off))
               for off in range(0, size, ED2K_PART_SIZE)]
    if size % ED2K_PART_SIZE == 0:
        digests.append(md4(b""))
    return md4(b"".join(digests)).hex()


def whole(inp):
    return input_bytes(inp, 0, input_size(inp))


def digest(algo, inp):
    if algo == "SHA1":
        return hashlib.sha1(whole(inp)).hexdigest()
    if algo == "MD5":
        return hashlib.md5(whole(inp)).hexdigest()
    if algo == "MD4":
        return md4(whole(inp)).hex()
    if algo == "ED2K":
        return ed2k(inp)
    raise ValueError(algo)


SUITE_INPUTS = [("lit", text) for text, _ in RFC_SUITE]
PATTERN_SIZES = (55, 56, 63, 64, 65, 1000)


def cases():
    out = []

    def add(algo, name, inp):
        out.append((name, algo, inp))

    def literal_name(prefix, text):
        return "%s-lit-%d" % (prefix, len(text))

    sha1_inputs = [
        ("lit", ""),
        ("lit", "abc"),
        ("lit", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
        ("rep", ord("a"), 1000000),
    ]
    for inp in sha1_inputs:
        name = "sha1-rep-a-1000000" if inp[0] == "rep" else literal_name("sha1", inp[1])
        add("SHA1", name, inp)
    for n in PATTERN_SIZES:
        add("SHA1", "sha1-pattern-%d" % n, ("pat", n))
    for algo in ("MD5", "MD4"):
        prefix = algo.lower()
        for inp in SUITE_INPUTS:
            add(algo, literal_name(prefix, inp[1]), inp)
        for n in PATTERN_SIZES:
            add(algo, "%s-pattern-%d" % (prefix, n), ("pat", n))
    for n in (0, 1, ED2K_PART_SIZE - 1, ED2K_PART_SIZE, ED2K_PART_SIZE + 1, 2 * ED2K_PART_SIZE):
        add("ED2K", "ed2k-pattern-%d" % n, ("pat", n))
    return out


def cpp_input(inp):
    if inp[0] == "lit":
        if not all(32 <= ord(ch) < 127 and ch not in '"\\' for ch in inp[1]):
            sys.exit("literal needs escaping: %r" % inp[1])
        return 'Input::Literal( "%s" )' % inp[1]
    if inp[0] == "rep":
        return "Input::Repeat( %s, %d )" % (
            "'%s'" % chr(inp[1]) if 32 < inp[1] < 127 else "0x%02X" % inp[1], inp[2])
    return "Input::Pattern( %d )" % inp[1]


def rows():
    return ['\t{ "%s", Algo::%s, %s,\n\t\t"%s" },' % (name, algo, cpp_input(inp), digest(algo, inp))
            for name, algo, inp in cases()]


def main():
    table = rows()
    if "--check" not in sys.argv[1:]:
        print("\n".join(table))
        return 0
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "HashLibTest.cpp")
    with open(path, encoding="ascii", newline="") as f:
        text = f.read().replace("\r\n", "\n")
    committed = text.split(BEGIN + "\n", 1)[1].split("\n" + END, 1)[0]
    if committed != "\n".join(table):
        print("HashLibTest.cpp differs from the generated table")
        return 1
    print("HashLibTest.cpp matches the generated table (%d rows)" % len(table))
    return 0


if __name__ == "__main__":
    sys.exit(main())
