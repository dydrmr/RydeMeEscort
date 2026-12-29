#!/usr/bin/env python3
"""Makes the request chime and the ryde-accepted chime from the two-ding chime:
tools/make-dings.py two_dings.wav request.wav accepted.wav
Request, the first ding: the second starts at 130 ms, while the first still rings. So the recording is kept up to 105 ms,
and the first ding's own tones, measured from it, ring on from there and die away to silence.
Accepted, the second ding: in the recording it slides up from 908 to 988 Hz over its first 200 ms and swells, which on
its own sounds harsh and out of tune. So it is made anew at the note it settles on, with its own long ring, the first
ding's make-up of tones and a soft start. Needs numpy."""
import sys
import wave

import numpy as np

RATE = 48000
BLEND = 720      # from the recording to the ringing on, over 15 ms
PEAK = 0.5446    # as loud as the two dings together
JOIN = 5040
SOFT = 384       # the accepted ding's start, eased in over 8 ms

with wave.open(sys.argv[1]) as w:
    assert (w.getframerate(), w.getnchannels(), w.getsampwidth()) == (RATE, 1, 2)
    x = np.frombuffer(w.readframes(w.getnframes()), "<i2") / 32768.0


def basis(tones, n):
    return np.stack([np.exp(-n / d) * f(2 * np.pi * hz * n / RATE) for hz, d in tones for f in (np.cos, np.sin)], 1)


def ringing(sound, start, stop, tones):
    """The dying tones that SOUND is made of from START to STOP, as a function of the sample number. TONES: first
    guesses of (Hz, decay in samples)."""
    n = np.arange(start, stop)

    def fit(tones):
        b = basis(tones, n - start)
        a = np.linalg.lstsq(b, sound[n], rcond=None)[0]
        return a, float(np.sqrt(np.mean((sound[n] - b @ a) ** 2)))

    step, best = 0.02, fit(tones)[1]
    while step > 1e-5:
        better = False
        for i in range(len(tones)):
            for hz, d in ((step * 5, 0), (-step * 5, 0), (0, step), (0, -step)):
                trial = list(tones)
                trial[i] = (tones[i][0] + hz, tones[i][1] * (1 + d))
                e = fit(trial)[1]
                if e < best:
                    tones, best, better = trial, e, True
        if not better:
            step /= 2
    a = fit(tones)[0]
    print("tones (Hz, decay ms):", [(round(f, 2), round(d / 48, 1)) for f, d in tones], "error", f"{best:.5f}")
    return lambda t: basis(tones, t - start) @ a


def save(y, fade, path):
    """Writes Y with its last FADE samples easing out."""
    y[-fade:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(1, fade + 1) / fade)
    with wave.open(path, "wb") as w:
        w.setnchannels(1), w.setsampwidth(2), w.setframerate(RATE)
        w.writeframes(np.round(y * 32767).astype("<i2").tobytes())


first = ringing(x, 2880, 5900, [(659.26, 8160.0), (1318.5, 5000.0), (2590.9, 2600.0)])
t = np.arange(57600)
y = first(t)
k = JOIN + BLEND
mix = np.clip((t[:k] - JOIN) / BLEND, 0, 1)
y[:k] = x[:k] * (1 - mix) + y[:k] * mix
request = y * PEAK / np.abs(y).max()
save(request, 24000, sys.argv[2])

# Hz, decay in samples, strength. The note and the first two decays are measured from the second ding; the strengths
# follow the first ding's, with the top one halved.
t = np.arange(96000)
y = sum(level * np.exp(-t / d) * np.sin(2 * np.pi * hz * t / RATE)
        for hz, d, level in [(987.77, 13200, 1.0), (1975.54, 9220, 0.22), (3881.9, 1680, 0.06)])
y[:SOFT] *= 0.5 - 0.5 * np.cos(np.pi * np.arange(SOFT) / SOFT)
early = slice(0, 14400)  # as loud as the request chime over the first 300 ms
y *= np.sqrt(np.mean(request[early] ** 2) / np.mean(y[early] ** 2))
save(y, 48000, sys.argv[3])
