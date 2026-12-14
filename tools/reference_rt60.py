"""Float64 reference for both RT60 algorithms (the C core must match it).

Algorithm 1, simple (integer on the board):
  first-order DC/high-pass y = x - x[-1] + (1 - 2^-5) y[-1]   (~80 Hz),
  started with x[-1] = x[0]
  10 ms block energy -> dB -> 3-block centred moving average
  peak block, then the first blocks at peak-5 dB and peak-25 dB (linear
  interpolation between blocks), RT60 = 3 (t25 - t5)   [T20]
  peak less than 35 dB above the noise floor -> T15: -5..-20 dB, x4

Algorithm 2, complex (float32 + CMSIS-DSP on the board):
  STFT: 256-point Hann frames, hop 128 (8 ms), |rfft|^2
  octave bands 250..4000 Hz (edges fc/sqrt2, fc*sqrt2) + broadband 177-5657 Hz
  per band: noise = mean of the last 10 % of frames, subtracted (ISO 3382 B)
  truncation (simplified Lundeby): first frame after the peak where the
  smoothed level is within 5 dB of the noise; a preliminary line fit of the
  level adds the energy of the missing tail (exponential sum)
  Schroeder backward integration, least-squares line between -5 and -25 dB
  (T20; T15 or T10 if the curve does not reach -25 dB)
  low confidence: r < 0.98 or peak-to-noise range < 30 dB

Usage:
  python tools/reference_rt60.py data/synthetic --check      # vs manifest.csv
  python tools/reference_rt60.py data/recordings/bedroom/x.wav --plot
"""
import argparse
import csv
import pathlib
import sys
import wave

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[1]
FS = 16000
BLOCK = 160
NFFT = 256
HOP = 128
BANDS = [250, 500, 1000, 2000, 4000]
BAND_NAMES = ["bb"] + [str(b) for b in BANDS]
# bin ranges: bins k with lo <= k * fs/N < hi
BIN_HZ = FS / NFFT


def band_bins(lo, hi):
    k = np.arange(NFFT // 2 + 1)
    f = k * BIN_HZ
    return k[(f >= lo) & (f < hi)]


BAND_BINS = [band_bins(BANDS[0] / np.sqrt(2), BANDS[-1] * np.sqrt(2))] + [
    band_bins(fc / np.sqrt(2), fc * np.sqrt(2)) for fc in BANDS]


def read_wav(path):
    with wave.open(str(path)) as w:
        assert w.getframerate() == FS and w.getsampwidth() == 2 and w.getnchannels() == 1
        return np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float64)


# ---------------------------------------------------------------- algorithm 1
def crossing(db, start, level):
    """Fractional index of the first block after start with db <= level."""
    for j in range(start + 1, len(db)):
        if db[j] <= level:
            return j - 1 + (db[j - 1] - level) / (db[j - 1] - db[j])
    return None


def alg1(x):
    from scipy.signal import lfilter

    a = 1.0 - 2.0 ** -5
    # y[n] = x[n] - x[n-1] + a y[n-1], started at x[-1] = x[0] so the DC
    # offset does not cause a start-up transient
    y = lfilter([1.0, -1.0], [1.0, -a], x - x[0])
    nb = len(y) // BLOCK
    e = np.sum(y[: nb * BLOCK].reshape(nb, BLOCK) ** 2, axis=1)
    db = 10 * np.log10(np.maximum(e, 1.0))
    sm = db.copy()
    sm[1:-1] = (db[:-2] + db[1:-1] + db[2:]) / 3
    k = int(np.argmax(sm))
    noise = float(np.mean(sm[int(0.9 * nb):]))
    rng = sm[k] - noise
    method, lo, hi, mult = ("T20", 5, 25, 3) if rng >= 35 else ("T15", 5, 20, 4)
    t1 = crossing(sm, k, sm[k] - lo)
    t2 = crossing(sm, k, sm[k] - hi)
    rt = None if t1 is None or t2 is None else mult * (t2 - t1) * BLOCK / FS
    return dict(rt60=rt, method=method, range_db=rng, env_db=sm, peak=k)


# ---------------------------------------------------------------- algorithm 2
def stft_bands(x):
    win = 0.5 - 0.5 * np.cos(2 * np.pi * np.arange(NFFT) / NFFT)  # periodic Hann
    nf = (len(x) - NFFT) // HOP + 1
    frames = np.stack([x[f * HOP: f * HOP + NFFT] * win for f in range(nf)])
    p = np.abs(np.fft.rfft(frames, axis=1)) ** 2
    return np.stack([p[:, b].sum(axis=1) for b in BAND_BINS], axis=1)  # (nf, 6)


def linfit(t, y):
    """Least squares y = a + k t; returns k, a, r."""
    tm, ym = t.mean(), y.mean()
    sxx = np.sum((t - tm) ** 2)
    sxy = np.sum((t - tm) * (y - ym))
    syy = np.sum((y - ym) ** 2)
    k = sxy / sxx
    r = abs(sxy) / np.sqrt(sxx * syy) if syy > 0 else 0.0
    return k, ym - k * tm, r


def schroeder_band(e):
    """RT60 of one band from its frame energies e (linear)."""
    nf = len(e)
    dt = HOP / FS
    noise = float(np.mean(e[int(0.9 * nf):]))
    sm = np.convolve(e, np.ones(3) / 3, mode="same")
    lvl = 10 * np.log10(np.maximum(sm, 1e-30))
    p = int(np.argmax(sm))
    ndb = 10 * np.log10(max(noise, 1e-30))
    rng = lvl[p] - ndb

    # truncation point: smoothed level within 5 dB of the noise floor
    lim = nf - 1
    for f in range(p + 1, nf):
        if lvl[f] <= ndb + 5:
            lim = f
            break
    # preliminary decay slope from peak-5 dB down to noise+10 dB
    sel = [f for f in range(p, lim + 1) if ndb + 10 <= lvl[f] <= lvl[p] - 5]
    tail = 0.0
    if len(sel) >= 3:
        k0, a0, _ = linfit(np.array(sel, float), lvl[sel])
        if k0 < 0:
            q = 10 ** (k0 / 10)  # energy ratio per frame
            tail = 10 ** ((a0 + k0 * lim) / 10) * q / (1 - q)

    ec = np.maximum(e[p: lim + 1] - noise, 0.0)
    s = np.cumsum(ec[::-1])[::-1] + tail
    L = 10 * np.log10(np.maximum(s / s[0], 1e-12))
    t = np.arange(len(L)) * dt

    for name, top, bot, in (("T20", -5, -25), ("T15", -5, -20), ("T10", -5, -15)):
        if L[-1] <= bot:
            break
    idx = np.where((L <= top) & (L >= bot))[0]
    if len(idx) < 3:
        return dict(rt60=None, r=0.0, method="-", range_db=rng, curve=L, t=t, ok=False)
    k, a, r = linfit(t[idx], L[idx])
    rt = -60.0 / k if k < 0 else None
    ok = rt is not None and r >= 0.98 and rng >= 30
    return dict(rt60=rt, r=r, method=name, range_db=rng, curve=L, t=t, ok=ok,
                fit=(a, k, t[idx[0]], t[idx[-1]]))


def alg2(x):
    eb = stft_bands(x)
    return {n: schroeder_band(eb[:, i]) for i, n in enumerate(BAND_NAMES)}


# ---------------------------------------------------------------- reporting
def fmt(v):
    return "  -  " if v is None else f"{v:5.2f}"


def analyse(path, truth=None, plot=False):
    x = read_wav(path)
    r1 = alg1(x)
    r2 = alg2(x)
    print(f"\n{path.name}")
    print(f"  alg1: RT60 {fmt(r1['rt60'])} s ({r1['method']}, range {r1['range_db']:.1f} dB)")
    print("  alg2: " + "  ".join(f"{n}:{fmt(r2[n]['rt60'])}{'' if r2[n]['ok'] else '?'}"
                                 for n in BAND_NAMES)
          + "   (? = low confidence)")
    print("        " + "  ".join(f"{n}:{r2[n]['method']} r={r2[n]['r']:.3f}" for n in BAND_NAMES))
    errs = []
    if truth:
        def err(est, true):
            return None if est is None else 100 * (est - true) / true
        if truth.get("bb"):
            e1 = err(r1["rt60"], truth["bb"])
            errs.append(("alg1 bb", e1))
        for n in BAND_NAMES:
            if truth.get(n):
                errs.append((f"alg2 {n}", err(r2[n]["rt60"], truth[n])))
        print("  error %: " + "  ".join(f"{n} {'FAIL' if e is None else f'{e:+.1f}'}"
                                        for n, e in errs))
    if plot:
        save_plot(path, r1, r2)
    return errs


def save_plot(path, r1, r2):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, (a1, a2) = plt.subplots(1, 2, figsize=(11, 4))
    tb = np.arange(len(r1["env_db"])) * BLOCK / FS
    a1.plot(tb, r1["env_db"] - r1["env_db"][r1["peak"]], lw=1)
    a1.axhline(-5, ls=":", c="gray")
    a1.axhline(-25, ls=":", c="gray")
    a1.set_title(f"alg 1 envelope, RT60 {fmt(r1['rt60'])} s")
    a1.set_xlabel("time (s)")
    a1.set_ylabel("dB re peak")
    for n in BAND_NAMES:
        d = r2[n]
        a2.plot(d["t"], d["curve"], lw=1, label=f"{n}: {fmt(d['rt60'])} s")
    a2.set_ylim(-45, 2)
    a2.set_title("alg 2 Schroeder curves")
    a2.set_xlabel("time after peak (s)")
    a2.legend(fontsize=8)
    fig.tight_layout()
    out = path.with_name(path.stem + "_rt60.png")
    fig.savefig(out, dpi=120)
    plt.close(fig)
    print(f"  plot: {out.relative_to(ROOT)}")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="+", type=pathlib.Path, help="WAV files or folders")
    ap.add_argument("--check", action="store_true",
                    help="compare with manifest.csv; exit 1 if a broadband error > 5 %% "
                         "(single bands scatter more: see validate_synthetic.py)")
    ap.add_argument("--plot", action="store_true")
    a = ap.parse_args()

    files, truth = [], {}
    for p in a.paths:
        p = p.resolve()
        if p.is_dir():
            files += sorted(p.glob("*.wav"))
            man = p / "manifest.csv"
            if man.exists():
                for row in csv.DictReader(open(man)):
                    truth[row["file"]] = {n: float(row["rt60_" + n]) if row["rt60_" + n] else None
                                          for n in BAND_NAMES}
        else:
            files.append(p)

    worst = []
    for f in files:
        errs = analyse(f, truth.get(f.stem), a.plot)
        worst += [(f.stem, n, e) for n, e in errs]

    if a.check:
        bb = [w for w in worst if w[1].endswith("bb")]
        bad = [w for w in bb if w[2] is None or abs(w[2]) > 5]
        print(f"\n{len(bb)} broadband estimates checked, {len(bad)} outside 5 %")
        for w in bad:
            print(f"  {w[0]} {w[1]}: {'no result' if w[2] is None else f'{w[2]:+.1f} %'}")
        sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
