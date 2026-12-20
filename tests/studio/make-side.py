#!/usr/bin/env python3
"""Makes a record side for the Recorder's, the Waveform's and App.audio's
tests: a 44.1 kHz 16-bit stereo WAV, 26 seconds, sounding like vinyl:

    0.0 -  2.0 s   the lead-in groove: surface noise (about -60 dBFS), the needle going down at 0.1 s
    2.0 -  8.0     track 1: left 440 Hz, right 660 Hz (left and right differ), peaks about -6 dBFS
    8.0 - 10.0     a gap (surface noise), a pop in it at 9.0
   10.0 - 16.0     track 2, with a quiet moment (0.4 s, too short for a gap) at 13.0
   16.0 - 17.2     a gap
   17.2 - 22.0     track 3
   22.0 - 26.0     the run-out groove

    make-side.py OUT.wav [--mono] [--clip] [--quiet]
        --mono   both channels the same     --clip   track 2 at full scale (clipping)
        --quiet  the music 40 dB down (a gain that's too low)
"""
import math, random, struct, sys, wave

out = sys.argv[1]
mono = "--mono" in sys.argv
clip = "--clip" in sys.argv
quiet = "--quiet" in sys.argv
RATE = 44100
random.seed(95)

TRACKS = [(2.0, 8.0), (10.0, 16.0), (17.2, 22.0)]
DIP = (13.0, 13.4)
LENGTH = 26.0
NOISE = 0.0017  # uniform +-: RMS about -60 dBFS

frames = bytearray()
n = int(LENGTH * RATE)
gain = 0.01 if quiet else 1.0
for i in range(n):
    t = i / RATE
    l = r = 0.0
    for k, (a, b) in enumerate(TRACKS):
        if a <= t < b and not (DIP[0] <= t < DIP[1]):
            # (5 ms fades, so the edges don't click)
            env = min(1.0, (t - a) / 0.005, (b - t) / 0.005)
            amp = 1.2 if clip and k == 1 else 0.5
            l = env * amp * gain * math.sin(2 * math.pi * 440 * t)
            r = env * amp * gain * 0.7 * math.sin(2 * math.pi * 660 * t + k)
    if mono:
        r = l
    nl = random.uniform(-NOISE, NOISE)
    nr = nl if mono else random.uniform(-NOISE, NOISE)
    l += nl
    r += nr
    if abs(t - 0.1) < 0.002 or abs(t - 9.0) < 0.0005:  # the needle going down; a pop
        l += 0.3 * gain
        r += 0.3 * gain if not mono else 0.0
        if mono:
            r = l
    l = max(-1.0, min(1.0, l))
    r = max(-1.0, min(1.0, r))
    frames += struct.pack("<hh", int(round(l * 32767)), int(round(r * 32767)))

w = wave.open(out, "wb")
w.setnchannels(2)
w.setsampwidth(2)
w.setframerate(RATE)
w.writeframes(bytes(frames))
w.close()
