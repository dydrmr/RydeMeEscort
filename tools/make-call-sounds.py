#!/usr/bin/env python3
"""Makes the sounds of a Ryder dialing: tools/make-call-sounds.py assets/sounds (the ringtones: make-ringtones.py)
rydeme_call_dial.wav, a number being entered: seven keys' tones, uneven, quiet.
rydeme_call_ringback.wav, the other end's phone ringing, heard faintly from the Ryder's phone.
rydeme_call_end.wav, the short beep as the call is ended. Needs numpy."""
import sys
import wave

import numpy as np

RATE = 16000


def save(name, y, peak):
    y = y * peak / np.abs(y).max()
    with wave.open(f"{sys.argv[1]}/{name}", "wb") as w:
        w.setnchannels(1), w.setsampwidth(2), w.setframerate(RATE)
        w.writeframes(np.round(y * 32767).astype("<i2").tobytes())


def tone(hz, seconds):
    return np.sin(2 * np.pi * hz * np.arange(int(RATE * seconds)) / RATE)


def eased(y, seconds):
    n = int(RATE * seconds)
    ramp = 0.5 - 0.5 * np.cos(np.pi * np.arange(n) / n)
    y = y.copy()
    y[:n] *= ramp
    y[-n:] *= ramp[::-1]
    return y


def muffled(y, hz, times=2):
    keep = np.exp(-2 * np.pi * hz / RATE)
    for _ in range(times):
        out, last = np.empty_like(y), 0.0
        for i, v in enumerate(y):
            out[i] = last = v * (1 - keep) + last * keep
        y = out
    return y


def quiet(seconds):
    return np.zeros(int(RATE * seconds))


ROWS, COLUMNS = (697, 770, 852, 941), (1209, 1336, 1477)
keys = [(0, 2, 0.10), (3, 1, 0.13), (1, 1, 0.21), (0, 0, 0.12), (2, 2, 0.16), (1, 0, 0.11), (2, 1, 0.0)]  # row, column, then a gap
dial = [quiet(0.02)]
for row, column, gap in keys:
    dial += [eased(tone(ROWS[row], 0.11) + tone(COLUMNS[column], 0.11), 0.008), quiet(gap + 0.02)]
save("rydeme_call_dial.wav", muffled(np.concatenate(dial), 2500, 1), 0.10)

save("rydeme_call_ringback.wav", eased(tone(440, 1.8) + tone(480, 1.8), 0.02), 0.05)

beep = tone(480, 0.17) + 0.5 * tone(620, 0.17) + 0.12 * tone(960, 0.17)
save("rydeme_call_end.wav", np.concatenate([quiet(0.02), eased(beep, 0.012), quiet(0.08)]), 0.12)
