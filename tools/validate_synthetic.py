"""Monte Carlo validation of both algorithms on synthetic decays.

A single noise decay has a random error that no algorithm can remove; it is
larger in narrow bands and for short RT60. ISO 3382-2 (A.1) gives the
expected standard deviation of T20 from one decay as
    sigma_T ~= 0.88 T sqrt(2.52 / (B T))   (B = bandwidth in Hz)
So per band we check the *bias* (mean error over many decays, must be < 5 %)
and compare the spread with that expectation.

Usage: python tools/validate_synthetic.py [--runs 20] [--snr 50] [--csv out.csv]
"""
import argparse
import csv
import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).parent))
import reference_rt60 as ref  # noqa: E402
import synth_decay as syn  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[1]
BW = {"bb": syn.BANDS[-1] * np.sqrt(2) - syn.BANDS[0] / np.sqrt(2)}
BW.update({str(b): b * (np.sqrt(2) - 1 / np.sqrt(2)) for b in syn.BANDS})


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--runs", type=int, default=20)
    ap.add_argument("--snr", type=float, default=50)
    ap.add_argument("--csv", type=pathlib.Path,
                    default=ROOT / "data" / "measurements" / "synthetic_validation.csv")
    a = ap.parse_args()

    rows, bad = [], []
    print(f"{a.runs} decays per RT60, SNR {a.snr:.0f} dB. bias = mean error, sd = spread, "
          "iso = expected sd from ISO 3382-2 (one decay)\n")
    print(f"{'RT60':>5} {'estimator':>10} {'bias %':>7} {'sd %':>6} {'iso %':>6}  fails")
    for rt in (0.3, 0.6, 1.0, 1.5, 2.5):
        est = {k: [] for k in ["alg1"] + [f"alg2 {n}" for n in ref.BAND_NAMES]}
        for i in range(a.runs):
            x = syn.make(rt, a.snr, seed=1000 + 100 * i + int(rt * 10)).astype(np.float64)
            est["alg1"].append(ref.alg1(x)["rt60"])
            r2 = ref.alg2(x)
            for n in ref.BAND_NAMES:
                est[f"alg2 {n}"].append(r2[n]["rt60"])
        for k, v in est.items():
            fails = sum(e is None for e in v)
            e = 100 * (np.array([x for x in v if x is not None]) - rt) / rt
            band = "bb" if k == "alg1" else k.split()[1]
            iso = 100 * 0.88 * np.sqrt(2.52 / (BW[band] * rt))
            bias, sd = float(np.mean(e)), float(np.std(e, ddof=1))
            flag = " <-- bias > 5 %" if abs(bias) > 5 or fails else ""
            print(f"{rt:5.1f} {k:>10} {bias:+7.1f} {sd:6.1f} {iso:6.1f}  {fails}{flag}")
            rows.append([rt, k, a.runs, f"{bias:.2f}", f"{sd:.2f}", f"{iso:.2f}", fails])
            if flag:
                bad.append((rt, k))
        print()

    a.csv.parent.mkdir(parents=True, exist_ok=True)
    with open(a.csv, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["rt60_true", "estimator", "runs", "bias_pct", "sd_pct", "iso_sd_pct", "fails"])
        w.writerows(rows)
    print(f"saved {a.csv.relative_to(ROOT)}")
    print("PASS: every bias within 5 %" if not bad else f"FAIL: {len(bad)} with bias > 5 %: {bad}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
