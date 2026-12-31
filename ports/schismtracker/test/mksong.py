#!/usr/bin/env python3
"""mksong.py FILE.mod - a small song for the tests: four channels, two
samples (a sine that loops, a decaying noise), slides, vibrato, arpeggio."""
import math, struct, sys

PERIODS = [428, 381, 339, 320, 285, 254, 226, 214]      # C-2 to C-3
sine = bytes(int(100 * math.sin(2 * math.pi * i / 32)) & 255 for i in range(64))
seed, noise = 1, bytearray()
for i in range(4000):
    seed = (seed * 1103515245 + 12345) & 0x7fffffff
    noise.append(int(((seed >> 16) % 200 - 100) * (1 - i / 4000)) & 255)

def sample(name, data, volume, loop):
    return struct.pack(">22sHBBHH", name, len(data) // 2, 0, volume, 0, len(data) // 2 if loop else 1)

def cell(period=0, instrument=0, effect=0, param=0):
    return bytes([instrument & 0xf0 | period >> 8, period & 255, (instrument & 15) << 4 | effect, param])

out = bytearray(b"leptos test".ljust(20, b"\0"))
out += sample(b"sine", sine, 48, True) + sample(b"noise", bytes(noise), 40, False)
out += sample(b"", b"", 0, False) * 29
out += bytes([2, 127]) + bytes([0, 1]).ljust(128, b"\0") + b"M.K."
for pattern in range(2):
    for row in range(64):
        p = PERIODS[(row // 4 * (3 if pattern else 2)) % 8]
        out += cell(p, 1, 0, 0x47) if row % 4 == 0 else cell(0, 0, 0, 0x47)     # arpeggio
        out += cell(856, 1, 4, 0x46) if row % 16 == 0 else cell(0, 0, 4, 0)     # vibrato
        out += cell(428, 2, 10, 2) if row % 8 == 4 else cell()                  # volume slide
        out += cell(214, 1, 1, 3) if row % 32 == 0 else cell(0, 0, 1, 3)        # slide up
open(sys.argv[1], "wb").write(out + sine + noise)
