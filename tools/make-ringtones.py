#!/usr/bin/env python3
"""Composes the ringtones a Ryder's phone can have: tools/make-ringtones.py assets/sounds src/vicehook/sounds [listen_folder]
Original tunes, all sound made here from plain waves: one short motif each, repeated after a short silence. The mod gets one
repeat of each, which it plays over and over, mono and muffled as from a pocket or a bag: ringtone_<name>.wav, and all of
them in ringtones.h. LISTEN_FOLDER: the clean ones, five repeats in stereo. Needs numpy."""
import os
import sys
import wave

import numpy as np

RATE = 44100
POCKET_RATE = 16000
POCKET_LOUD = 0.11  # as loud as the request chime at most
rng = np.random.default_rng(7)


def hz(note):
    return 440.0 * 2 ** ((note - 69) / 12)


def times(seconds):
    return np.arange(int(RATE * seconds)) / RATE


def struck(note, partials, length, noise=0.0, attack=0.002):
    """Something struck: PARTIALS are (times the note, strength, seconds to die away)."""
    t = times(length)
    y = sum(a * np.exp(-t / d) * np.sin(2 * np.pi * hz(note) * k * t) for k, a, d in partials if hz(note) * k < 18000)
    if noise:
        y = y + noise * np.exp(-t / 0.004) * rng.uniform(-1, 1, len(t))
    y *= np.minimum(t / attack, 1)
    return y * np.minimum((length - t) / 0.02, 1)


def shaker(n, d):
    t = times(0.07)
    x = rng.uniform(-1, 1, len(t))
    return np.diff(x, prepend=0) * np.exp(-t / 0.018) * np.minimum(t / 0.006, 1)


# All soon silent, so that the pause between two rings is one.
def mallet(n, d): return struck(n, [(1, 1, 0.13), (3.95, 0.30, 0.045), (9.4, 0.07, 0.02)], 0.6, 0.12)
def soft_mallet(n, d): return struck(n, [(1, 1, 0.17), (3.9, 0.10, 0.04)], 0.7, 0.03, 0.005)
def rosewood(n, d): return struck(n, [(1, 1, 0.075), (3.0, 0.45, 0.04), (6.3, 0.15, 0.02)], 0.4, 0.15)
def chime(n, d): return struck(n, [(1, 1, 0.20), (2.0, 0.25, 0.14), (2.76, 0.28, 0.10), (5.4, 0.16, 0.05)], 0.9, 0.02)
def crystal(n, d): return struck(n, [(1, 1, 0.24), (2.0, 0.45, 0.16), (4.0, 0.18, 0.08), (6.0, 0.08, 0.05)], 1.0, 0, 0.003)
def celesta(n, d): return struck(n, [(1, 1, 0.22), (4.0, 0.22, 0.07), (2.0, 0.10, 0.12)], 0.9, 0.05)
def thumb(n, d): return struck(n, [(1, 1, 0.19), (2.0, 0.14, 0.12), (5.8, 0.25, 0.04), (8.9, 0.06, 0.02)], 0.8, 0.07)


def tingle(n, d):  # a small bell that is struck fast, over and over
    t = times(d)
    y = sum(a * np.sin(2 * np.pi * hz(n) * k * t) for k, a in ((1, 1), (2.41, 0.4), (4.2, 0.2)))
    return y * np.exp(-(t % 0.055) / 0.045) * np.minimum(t / 0.004, 1) * np.minimum((d - t) / 0.06, 1)


def panpipe(n, d):  # blown: a chiff, then a hollow note with some breath in it
    length = d + 0.10
    t = times(length)
    f = hz(n) * (1 - 0.03 * np.exp(-t / 0.03)) * (1 + 0.004 * np.sin(2 * np.pi * 5.2 * t) * np.minimum(t / 0.25, 1))
    p = 2 * np.pi * np.cumsum(f) / RATE
    breath = rng.normal(0, 1, len(t))
    size = np.fft.rfftfreq(len(t), 1 / RATE)
    breath = np.fft.irfft(np.fft.rfft(breath) * np.exp(-((size - hz(n) * 2) / (hz(n) * 0.7)) ** 2), len(t))
    breath /= np.abs(breath).max() + 1e-9
    y = np.sin(p) + 0.05 * np.sin(2 * p) + 0.22 * np.sin(3 * p) + breath * (0.10 + 0.5 * np.exp(-t / 0.03))
    return y * np.minimum(t / 0.018, 1) * np.clip((length - t) / 0.10, 0, 1)


def pad(n, d):  # a warm digital choir of a synth
    length = d + 0.25
    t = times(length)
    y = sum(np.sin(2 * np.pi * hz(n) * k * (1 + o) * t + 9 * o * 1000) * a for k, a in ((1, 1), (2, 0.4), (3, 0.16)) for o in (-0.003, 0.003))
    return y * np.minimum(t / 0.06, 1) * np.clip((length - t) / 0.25, 0, 1)


def drum(n, d):  # a small hand drum
    t = times(0.25)
    return (np.sin(2 * np.pi * (hz(n) * t + 1.2 * (1 - np.exp(-t / 0.015)))) * np.exp(-t / 0.07) + 0.15 * np.exp(-t / 0.004) * rng.uniform(-1, 1, len(t))) * np.minimum((0.25 - t) / 0.03, 1)


def motif(bpm, beats, parts, room=0.08):
    """PARTS: (instrument, loudness, left -1..1 right, [(beat, note or notes, beats long[, strength])]). Played five times;
    the rest rings on after. Returns the sound and how many samples one repeat is."""
    turns = 5
    beat = 60 / bpm
    phrase = int(round(beats * beat * RATE))
    out = np.zeros((phrase * turns + int(1.6 * RATE), 2))
    for make, loud, side, notes in parts:
        for at, chord, long, *strength in notes:
            for n in chord if isinstance(chord, (list, tuple)) else [chord]:
                y = make(n, long * beat) * loud * (strength[0] if strength else 1)
                for turn in range(turns):
                    s = turn * phrase + int(at * beat * RATE)
                    e = min(len(out), s + len(y))
                    out[s:e, 0] += y[:e - s] * np.cos((side + 1) * np.pi / 4)
                    out[s:e, 1] += y[:e - s] * np.sin((side + 1) * np.pi / 4)
    n = int(0.9 * RATE)  # a small bright room
    size = 1 << int(np.ceil(np.log2(len(out) + n)))
    for side in (0, 1):
        tail = rng.normal(0, 1, n) * np.exp(-np.arange(n) / RATE / 0.20)
        tail = np.convolve(tail, np.ones(5) / 5, "same")
        tail[:int(0.008 * RATE)] = 0
        tail /= np.sqrt(np.sum(tail ** 2))
        out[:, side] += np.fft.irfft(np.fft.rfft(out[:, side], size) * np.fft.rfft(tail, size), size)[:len(out)] * room
    fade = int(0.5 * RATE)
    out[-fade:] *= np.linspace(1, 0, fade)[:, None] ** 2
    return out, phrase


def loudest(y):  # over a tenth of a second
    return np.sqrt(np.convolve(y ** 2, np.ones(4410) / 4410, "same").max())


def from_a_pocket(y, phrase):
    """One repeat, as it sounds in the middle of the others, muffled, at POCKET_RATE."""
    y = y[:phrase * 4].mean(1)
    n = len(y)
    f = np.fft.rfftfreq(n, 1 / RATE)
    tones = np.fft.rfft(y) / (1 + (f / 2200) ** 2)
    m = int(round(n * POCKET_RATE / RATE))
    y = np.fft.irfft(np.where(f < POCKET_RATE * 0.47, tones, 0)[:m // 2 + 1], m)
    one = int(round(phrase * POCKET_RATE / RATE))
    y = y[one * 2:one * 3]
    edge = int(0.002 * POCKET_RATE)
    y[-edge:] *= np.linspace(1, 0, edge)
    return y * POCKET_LOUD / np.sqrt(np.convolve(y ** 2, np.ones(1600) / 1600, "same").max())


def save(path, y, rate):
    y = np.round(np.clip(y, -1, 1) * 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1 if y.ndim == 1 else 2), w.setsampwidth(2), w.setframerate(rate)
        w.writeframes(y.tobytes())


TUNES = {
    # marimba. ring-ee-ding-ding: long, short, and two the same
    "ring_ee_ding_ding": lambda: motif(150, 4, [(mallet, 1, 0.1, [(0, 76, 1), (0.75, 79, 1), (1, 84, 1), (1.75, 84, 1)]), (mallet, 0.5, -0.2, [(0, 60, 1), (1, 64, 1), (1.75, 64, 1)])]),
    "knock_knock": lambda: motif(132, 3.5, [(rosewood, 1, 0, [(0, 81, 1), (0.25, 81, 1), (0.75, 88, 1), (1.25, 85, 1)]), (rosewood, 0.6, -0.3, [(0, 69, 1), (0.75, 73, 1), (1.25, 69, 1)])]),
    "skipping_stone": lambda: motif(144, 4, [(mallet, 1, 0.15, [(0, 86, 1), (0.5, 81, 1), (0.75, 83, 1), (1.25, 78, 1), (1.75, 81, 1)]), (soft_mallet, 0.6, -0.3, [(0, 62, 1), (1.25, 66, 1)])]),
    "doorstep": lambda: motif(120, 3.5, [(soft_mallet, 1, 0, [(0, (72, 76), 1), (0.5, (72, 76), 1), (0.75, (74, 79), 1), (1.25, (76, 81), 1)]), (soft_mallet, 0.6, -0.3, [(0, 57, 1), (1.25, 53, 1)])]),
    # chimes
    "ting_a_ling": lambda: motif(126, 3.5, [(tingle, 0.8, 0.1, [(0, 88, 0.75), (1, 93, 0.75)]), (chime, 0.5, -0.2, [(0, 76, 1), (1, 81, 1)])]),
    "three_drops": lambda: motif(138, 4, [(crystal, 1, 0.2, [(0, 91, 1), (0.5, 88, 1), (1, 95, 1), (1.5, 95, 1)]), (crystal, 0.45, -0.3, [(0, 76, 1), (1, 80, 1)])], 0.22),
    "front_desk": lambda: motif(120, 4, [(chime, 1, 0, [(0, 84, 1), (0.25, 84, 1), (0.5, 84, 1), (1.25, 89, 1)]), (chime, 0.4, 0.3, [(1.25, 77, 1)])]),
    "snow_globe": lambda: motif(112, 3.5, [(celesta, 1, 0.1, [(0, 83, 1), (0.25, 86, 1), (0.5, 90, 1), (1, 88, 1), (1.25, 90, 1)]), (celesta, 0.5, -0.3, [(0, 71, 1), (1, 67, 1)])], 0.22),
    # the hopeful museum and encyclopedia discs of the 1990s
    "field_guide": lambda: motif(116, 4.5, [(panpipe, 0.55, 0.1, [(0, 74, 0.4), (0.5, 79, 0.2), (0.75, 81, 0.45), (1.5, 86, 0.8)]), (thumb, 0.5, -0.3, [(0, 62, 1), (0.75, 67, 1), (1.5, 69, 1)]),
                                              (pad, 0.10, 0, [(0, (55, 62, 66, 69), 2.2)])], 0.22),
    "world_atlas": lambda: motif(126, 4.5, [(thumb, 1, 0.25, [(0, 77, 1), (0.5, 72, 1), (0.75, 75, 1), (1.25, 79, 1), (1.75, 77, 1)]), (thumb, 0.7, -0.3, [(0, 53, 1), (0.75, 60, 1), (1.5, 58, 1)]),
                                              (drum, 0.6, 0, [(0, 45, 1), (0.75, 52, 1), (1.25, 45, 1), (1.75, 52, 1)]), (pad, 0.07, 0, [(0, (56, 60, 63, 67), 2)])]),
    "planetarium": lambda: motif(104, 4, [(crystal, 0.8, 0.2, [(0, 81, 1), (0.25, 85, 1), (0.5, 88, 1), (0.75, 92, 1), (1.25, 90, 1)]), (pad, 0.16, 0, [(0, (50, 57, 64, 68), 1.9)]), (soft_mallet, 0.6, -0.2, [(0, 57, 1), (1.25, 62, 1)])], 0.28),
    "rainforest_wing": lambda: motif(120, 4.5, [(soft_mallet, 1, -0.25, [(0, 67, 1), (0.25, 71, 1), (0.75, 74, 1), (1.25, 71, 1), (1.5, 74, 1)]), (panpipe, 0.45, 0.25, [(0.75, 83, 0.3), (1.5, 86, 0.7)]),
                                                  (drum, 0.6, 0, [(0, 43, 1), (0.75, 50, 1), (1.5, 43, 1)]), (shaker, 0.12, 0.4, [(i * 0.25, 0, 1, 1 if i % 3 == 0 else 0.4) for i in range(8)])], 0.2),
}

if __name__ == "__main__":
    sounds, headers = sys.argv[1:3]
    total = 0
    with open(os.path.join(headers, "ringtones.h"), "w") as h:
        h.write("// Generated by tools/make-ringtones.py. Do not edit. One repeat of each; the names are in src/core/calls.cpp.\n#pragma once\n")
        for name, make in TUNES.items():
            y, phrase = make()
            path = os.path.join(sounds, f"ringtone_{name}.wav")
            save(path, from_a_pocket(y, phrase), POCKET_RATE)
            data = open(path, "rb").read()
            total += len(data)
            h.write(f"\nalignas(4) static const unsigned char kRingtone_{name}[{len(data)}] = {{\n")
            h.write(",\n".join(",".join(str(b) for b in data[i:i + 40]) for i in range(0, len(data), 40)) + "};\n")
            if len(sys.argv) > 3:
                os.makedirs(sys.argv[3], exist_ok=True)
                save(os.path.join(sys.argv[3], name + ".wav"), np.tanh(y * 0.24 / loudest(y.mean(1))) * 0.95, RATE)
    print(len(TUNES), "ringtones,", total, "bytes")
