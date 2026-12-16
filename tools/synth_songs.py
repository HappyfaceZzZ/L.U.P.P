"""Synthesises short 'songs' (drums, bass, pad, pluck) as demo material for screenshots.
Writes 32-bit float WAVs: three references with different character and one 'mix'."""
import sys
import numpy as np
from scipy.signal import butter, lfilter
from scipy.io import wavfile

SR = 44100
rng = np.random.default_rng(7)

def lp(x, hz, order=2):
    b, a = butter(order, hz / (SR / 2), 'low'); return lfilter(b, a, x)

def hp(x, hz, order=2):
    b, a = butter(order, hz / (SR / 2), 'high'); return lfilter(b, a, x)

def bp(x, lo, hi):
    b, a = butter(2, [lo / (SR / 2), hi / (SR / 2)], 'band'); return lfilter(b, a, x)

def env(n, attack, decay):
    t = np.arange(n) / SR
    e = np.exp(-t / decay)
    if attack > 0:
        e *= np.clip(t / attack, 0, 1)
    return e

def saw(freq, n, phase=0.0):
    t = np.arange(n) / SR
    return 2.0 * ((t * freq + phase) % 1.0) - 1.0

def song(bpm, root_midi, length_s, *, bright=1.0, width=1.0, bass_amt=1.0, drive=1.0,
         dark_hz=None, hat_amt=1.0, seed=1):
    r = np.random.default_rng(seed)
    n = int(length_s * SR)
    L = np.zeros(n); R = np.zeros(n)
    beat = 60.0 / bpm
    bar = 4 * beat
    prog = [0, -4, 3, -2]          # i - VI - III - VII (minor-ish)
    nbars = int(length_s / bar)

    def add(sig, start, pan=0.0, gain=1.0):
        i0 = int(start * SR)
        if i0 >= n: return
        m = min(len(sig), n - i0)
        gl = gain * np.cos((pan + 1) * np.pi / 4) * np.sqrt(2)
        gr = gain * np.sin((pan + 1) * np.pi / 4) * np.sqrt(2)
        L[i0:i0 + m] += sig[:m] * gl
        R[i0:i0 + m] += sig[:m] * gr

    def add_stereo(sl, sr_, start, gain=1.0):
        i0 = int(start * SR)
        if i0 >= n: return
        m = min(len(sl), n - i0)
        L[i0:i0 + m] += sl[:m] * gain
        R[i0:i0 + m] += sr_[:m] * gain

    # one-shots
    kn = int(0.45 * SR)
    tk = np.arange(kn) / SR
    kick = np.sin(2 * np.pi * np.cumsum(45 + 110 * np.exp(-tk / 0.04)) / SR) * env(kn, 0.001, 0.18)
    kick += 0.3 * hp(r.standard_normal(kn), 2000) * env(kn, 0, 0.004)
    sn = int(0.3 * SR)
    snare = 0.8 * bp(r.standard_normal(sn), 900, 7000) * env(sn, 0.001, 0.09) + 0.5 * np.sin(2 * np.pi * 190 * np.arange(sn) / SR) * env(sn, 0, 0.05)
    hn = int(0.12 * SR)
    hat = hp(r.standard_normal(hn), 7000, 4) * env(hn, 0, 0.025)
    ohat = hp(r.standard_normal(int(0.4 * SR)), 6000, 4) * env(int(0.4 * SR), 0, 0.12)

    for b in range(nbars):
        t0 = b * bar
        section = 0 if b < 2 else 1 if b < 6 else 2       # intro, verse, chorus
        chord = root_midi + prog[b % 4]
        f_root = 440 * 2 ** ((chord - 69) / 12)

        # pad: minor triad, detuned per side for width
        pn = int(bar * SR)
        tones = [0, 3, 7, 12]
        pl = np.zeros(pn); pr = np.zeros(pn)
        for k, semi in enumerate(tones):
            f = f_root * 2 ** (semi / 12) * 2
            pl += saw(f * (1 - 0.003 * width), pn, 0.1 * k)
            pr += saw(f * (1 + 0.003 * width), pn, 0.37 * k)
        pe = env(pn, 0.4, 3.0)
        pl = lp(pl, 2500 * bright) * pe; pr = lp(pr, 2500 * bright) * pe
        mid = 0.5 * (pl + pr); side = 0.5 * (pl - pr) * width
        add_stereo(mid + side, mid - side, t0, 0.05 if section else 0.07)

        # bass
        if section >= 1:
            for q in range(8):
                bn = int(beat / 2 * SR)
                bs = lp(saw(f_root / 2, bn), 380 + 200 * (q % 2)) * env(bn, 0.003, 0.18)
                add(bs, t0 + q * beat / 2, 0.0, 0.32 * bass_amt)

        # drums
        for q in range(4):
            tb = t0 + q * beat
            if section == 2 or (section == 1 and q % 2 == 0):
                add(kick, tb, 0.0, 0.85)
            if section >= 1 and q % 2 == 1:
                add(snare, tb, 0.05, 0.35)
            for e in range(2):
                vel = 0.18 if e == 0 else 0.11
                add(hat, tb + e * beat / 2, 0.25 * width, vel * hat_amt * bright)
            if section == 2 and q == 3:
                add(ohat, tb + beat / 2, -0.3 * width, 0.10 * hat_amt * bright)

        # pluck arpeggio in the chorus
        if section == 2:
            for s16 in range(16):
                semi = [0, 7, 12, 15, 12, 7, 3, 7][s16 % 8]
                f = f_root * 4 * 2 ** (semi / 12)
                pk = int(beat / 4 * SR)
                sq = np.sign(np.sin(2 * np.pi * f * np.arange(pk) / SR))
                sq = lp(sq, 3500 * bright) * env(pk, 0.002, 0.08)
                add(sq, t0 + s16 * beat / 4, (0.6 if s16 % 2 else -0.6) * width, 0.06)

    x = np.stack([L, R])
    if dark_hz:
        x = np.stack([lp(x[0], dark_hz, 2), lp(x[1], dark_hz, 2)])
    # "mastering": gentle drive into a soft clipper
    x = x / (np.max(np.abs(x)) + 1e-9) * 0.9
    x = np.tanh(x * drive) / np.tanh(drive)
    return (x * 0.95).astype(np.float32)

def write(path, x):
    wavfile.write(path, SR, x.T)

if __name__ == "__main__":
    out = sys.argv[1]
    write(f"{out}/Neon Skyline (master).wav", song(124, 57, 46, bright=1.6, width=1.4, drive=3.2, hat_amt=1.3, seed=11))
    write(f"{out}/Warm Tape (master).wav",   song(118, 55, 46, bright=0.9, width=1.0, drive=2.2, dark_hz=9000, seed=12))
    write(f"{out}/Club Weight (master).wav", song(128, 53, 46, bright=1.2, width=1.1, bass_amt=1.6, drive=3.6, seed=13))
    write(f"{out}/My Song mix v3.wav",       song(122, 57, 46, bright=0.8, width=0.6, drive=1.4, hat_amt=0.8, seed=21))
    print("ok")
