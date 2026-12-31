#!/usr/bin/env python3
"""A copy of a TrueType font under another family name, the rest unchanged:

    python3 tests/renamefont.py IN.ttf OUT.ttf "Family" Regular|Bold

skins/nextstep's font was made with it, from Liberation Sans 2.1.5. A skin's
sharp text (Skin::applyText()) is a rule for a family, for as long as a program
runs: with Windows 95's own font it would change Windows 95's text too, once
that skin is chosen again. (Liberation's licence, the SIL OFL, asks for another
name in a changed copy anyway.)"""
import struct, sys

source, out, family, style = sys.argv[1:]
data = open(source, "rb").read()
count = struct.unpack(">H", data[4:6])[0]
tables = {}
for i in range(count):
    tag, _, at, size = struct.unpack(">4sLLL", data[12 + 16*i:28 + 16*i])
    tables[tag] = data[at:at + size]

full = family if style == "Regular" else "%s %s" % (family, style)
new = {1: family, 2: style, 3: "%s %s, from Liberation Sans" % (full, style), 4: full,
       6: "%s-%s" % (family.replace(" ", ""), style)}
old = tables[b"name"]
_, n, strings = struct.unpack(">HHH", old[:6])
records, text = [], b""
for i in range(n):
    platform, encoding, language, name, size, at = struct.unpack(">6H", old[6 + 12*i:18 + 12*i])
    value = old[strings + at:strings + at + size]
    if name in (7, 10, 16, 17, 18, 21, 22):  # trademark, description, other family names
        continue
    if name in new:
        value = new[name].encode("mac_roman" if platform == 1 else "utf-16-be")
    records.append(struct.pack(">6H", platform, encoding, language, name, len(value), len(text)))
    text += value
tables[b"name"] = struct.pack(">HHH", 0, len(records), 6 + 12*len(records)) + b"".join(records) + text


def checksum(block):
    block += b"\0" * (-len(block) % 4)
    return sum(struct.unpack(">%dL" % (len(block) // 4), block)) & 0xffffffff


tables.pop(b"DSIG", None)  # (a signature of the font as it was)
tables[b"head"] = tables[b"head"][:8] + b"\0\0\0\0" + tables[b"head"][12:]
count = len(tables)
power = 1
while power * 2 <= count:
    power *= 2
header = data[:4] + struct.pack(">4H", count, power * 16, power.bit_length() - 1, (count - power) * 16)
at, directory, body, head = 12 + 16*count, b"", b"", 0
for tag in sorted(tables):
    block = tables[tag]
    if tag == b"head":
        head = at + len(body)
    directory += struct.pack(">4sLLL", tag, checksum(block), at + len(body), len(block))
    body += block + b"\0" * (-len(block) % 4)
font = bytearray(header + directory + body)
font[head + 8:head + 12] = struct.pack(">L", (0xB1B0AFBA - checksum(bytes(font))) & 0xffffffff)
open(out, "wb").write(font)
