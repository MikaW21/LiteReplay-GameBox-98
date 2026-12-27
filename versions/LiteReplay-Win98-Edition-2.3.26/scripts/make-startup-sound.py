"""Render LiteReplay's original 2.4-second startup chord using the standard library."""

from array import array
from math import cos, exp, pi, sin, sqrt
from pathlib import Path
import sys
import wave


RATE = 22050
DURATION = 2.4
# MIDI note, start time, gain, stereo position.
VOICES = (
    (50, 0.00, 0.54, -0.15),
    (57, 0.06, 0.38,  0.19),
    (64, 0.18, 0.28, -0.26),
    (69, 0.38, 0.32,  0.25),
    (66, 0.48, 0.32, -0.19),
)


def synthesize():
    length = round(RATE * DURATION)
    channels = [[0.0] * length for _ in range(2)]
    for note, start, gain, pan in VOICES:
        omega = 2 * pi * 440 * 2 ** ((note - 69) / 12)
        left, right = sqrt((1 - pan) / 2), sqrt((1 + pan) / 2)
        offset = round(start * RATE)
        for i in range(length - offset):
            t = i / RATE
            phase = omega * t
            # A struck tine with a brief FM overtone, then a soft electric-piano tail.
            attack = 1 - exp(-t / 0.011)
            body = sin(phase + 0.62 * exp(-t / 0.12) * sin(phase * 2.01))
            bell = 0.13 * sin(phase * 3.98) * exp(-t / 0.21)
            sample = gain * attack * (body * exp(-t / 0.48) + bell)
            channels[0][i + offset] += left * sample
            channels[1][i + offset] += right * sample
    pcm = array("h")
    peak = max(max(abs(v) for v in channel) for channel in channels)
    scale = 32767 * 0.38 / peak
    for i in range(length):
        fade = min(1.0, (length - 1 - i) / (RATE * 0.16))
        gain = scale * (0.5 - 0.5 * cos(pi * fade))
        for channel in channels:
            pcm.append(round(channel[i] * gain))
    if sys.byteorder != "little":
        pcm.byteswap()
    return pcm.tobytes()


if __name__ == "__main__":
    target = Path(__file__).resolve().parents[1] / "bin/windows-x64/assets/startup.wav"
    with wave.open(str(target), "wb") as wav:
        wav.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
        wav.writeframes(synthesize())
