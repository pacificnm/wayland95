#!/usr/bin/env python3
"""Writes a made-up side of a record as a 24-bit stereo WAV at 44.1 kHz, for
the Recorder's, the Waveform's and App.audio's tests: 2 s of lead-in groove
(surface noise at about -60 dB), three "tracks" (tones, the right channel a
little quieter than the left, and different) of 6, 5 and 4 seconds with gaps of groove
between them (2 s and 1.2 s), then 3 s of run-out groove.

    make-side.py OUT.wav [--mono] [--clip]
      --mono: the same in both channels   --clip: the second track at full scale
"""
import math, random, struct, sys, wave

out = sys.argv[1]
mono, clip = "--mono" in sys.argv, "--clip" in sys.argv
rate = 44100
random.seed(7)
parts = [("groove", 2.0), ("tone", 6.0, 440), ("groove", 2.0), ("tone", 5.0, 660), ("groove", 1.2), ("tone", 4.0, 330), ("groove", 3.0)]
frames = bytearray()
noise = 10 ** (-60 / 20)
for i, p in enumerate(parts):
    n = int(p[1] * rate)
    for k in range(n):
        if p[0] == "groove":
            l = r = (random.random() * 2 - 1) * noise * 1.7
            if not mono:
                r = (random.random() * 2 - 1) * noise * 1.7
        else:
            amp = 1.0 if (clip and i == 3) else 10 ** (-12 / 20)
            env = min(1.0, k / 441, (n - k) / 441)       # 10 ms in and out
            s = math.sin(2 * math.pi * p[2] * k / rate) * amp * env
            l = s + (random.random() * 2 - 1) * noise
            # (the right channel: a little quieter, and not the same sound: stereo)
            s2 = math.sin(2 * math.pi * p[2] * 1.5 * k / rate) * amp * env
            r = l if mono else (0.6 * s + 0.4 * s2) * 10 ** (-2 / 20) + (random.random() * 2 - 1) * noise
        for v in (l, r):
            iv = max(-8388608, min(8388607, int(round(v * 8388607))))
            frames += struct.pack("<i", iv)[:3]
with wave.open(out, "wb") as w:
    w.setnchannels(2)
    w.setsampwidth(3)
    w.setframerate(rate)
    w.writeframes(bytes(frames))
