"""Synthetic room decays with a known RT60, as 16 kHz int16 WAVs.

Model: noise * exp(-6.908 t / RT60) after an onset at 50 ms (like the board's
pre-trigger), plus a steady noise floor SNR dB below the decay's start level.
-6.908 = ln(10^-3): the energy falls by 60 dB after RT60 seconds.

Sets written to data/synthetic/ (list in manifest.csv):
  uniform_rtX_snrY   white noise, the same RT60 in every band
  *_drift            plus slow low-frequency wander, like the board's mic
  band_*             octave bands with different RT60 each (no broadband truth)

Usage: python tools/synth_decay.py
"""
import csv
import pathlib
import wave

import numpy as np
from scipy.signal import butter, sosfilt

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "data" / "synthetic"
FS = 16000
N = 24000  # 1.5 s, same as the board's capture
ONSET = 0.05  # s
BANDS = [250, 500, 1000, 2000, 4000]


def envelope(t, rt60):
    """Amplitude envelope: energy -60 dB after rt60 seconds."""
    return np.where(t >= ONSET, np.exp(-6.908 * (t - ONSET) / rt60), 0.0)


def octave(x, fc):
    sos = butter(4, [fc / np.sqrt(2), fc * np.sqrt(2)], "bandpass", fs=FS, output="sos")
    return sosfilt(sos, x)


def make(rt60_bands, snr_db, seed, drift=False):
    """rt60_bands: one value (uniform) or one per octave band."""
    rng = np.random.default_rng(seed)
    t = np.arange(N) / FS
    if np.isscalar(rt60_bands):
        sig = rng.standard_normal(N) * envelope(t, rt60_bands)
    else:
        sig = sum(octave(rng.standard_normal(N), fc) * envelope(t, rt)
                  for fc, rt in zip(BANDS, rt60_bands))
    # decay start level = mean square of the first 10 ms after the onset
    i0 = int(ONSET * FS)
    start_ms = np.mean(sig[i0:i0 + 160] ** 2)
    noise = rng.standard_normal(N)
    if not np.isscalar(rt60_bands):  # keep the noise in the same band range
        noise = sum(octave(noise, fc) for fc in BANDS)
    noise *= np.sqrt(start_ms * 10 ** (-snr_db / 10) / np.mean(noise ** 2))
    x = sig + noise
    if drift:  # random-walk wander below ~20 Hz, roughly like the board's recording
        lp = butter(2, 20, "lowpass", fs=FS, output="sos")
        w = sosfilt(lp, rng.standard_normal(N)).cumsum()
        x += (w - w.mean()) / np.max(np.abs(w)) * 0.05 * np.max(np.abs(x))
    x *= 0.5 * 32767 / np.max(np.abs(x))  # peak at -6 dBFS
    return np.round(x).astype(np.int16)


def save(path, x):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes(x.astype("<i2").tobytes())


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    rows = []
    seed = 1
    for snr in (60, 45):
        for rt in (0.3, 0.6, 1.0, 1.5, 2.5):
            name = f"uniform_rt{rt:.1f}_snr{snr}"
            save(OUT / f"{name}.wav", make(rt, snr, seed))
            rows.append([name, snr, rt] + [rt] * len(BANDS))
            seed += 1
    name = "uniform_rt0.6_snr45_drift"
    save(OUT / f"{name}.wav", make(0.6, 45, seed, drift=True))
    rows.append([name, 45, 0.6] + [0.6] * len(BANDS))
    seed += 1
    for name, rts in (("band_bathroom", [1.6, 1.4, 1.2, 1.0, 0.8]),
                      ("band_bedroom", [0.5, 0.45, 0.4, 0.35, 0.3])):
        save(OUT / f"{name}.wav", make(rts, 50, seed))
        rows.append([name, 50, ""] + rts)
        seed += 1

    with open(OUT / "manifest.csv", "w", newline="") as f:
        wr = csv.writer(f)
        wr.writerow(["file", "snr_db", "rt60_bb"] + [f"rt60_{b}" for b in BANDS])
        wr.writerows(rows)
    print(f"wrote {len(rows)} files + manifest.csv to {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
