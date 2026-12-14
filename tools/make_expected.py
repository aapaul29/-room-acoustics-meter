"""Write host/tests/expected.csv: Python reference results for every WAV in
data/synthetic and data/recordings. The C test (host/tests/test_reference.c)
must reproduce them. Re-run after adding recordings or changing the reference.

Usage: python tools/make_expected.py
"""
import csv
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).parent))
import reference_rt60 as ref  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[1]


def main():
    files = sorted((ROOT / "data" / "synthetic").glob("*.wav"))
    files += sorted((ROOT / "data" / "recordings").rglob("*.wav"))
    out = ROOT / "host" / "tests" / "expected.csv"
    with open(out, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["file", "alg1_s", "alg1_method"]
                   + [c for n in ref.BAND_NAMES for c in (f"rt_{n}", f"method_{n}")])
        for p in files:
            x = ref.read_wav(p)
            r1 = ref.alg1(x)
            r2 = ref.alg2(x)
            row = [p.relative_to(ROOT).as_posix(),
                   -1 if r1["rt60"] is None else f"{r1['rt60']:.5f}",
                   r1["method"] if r1["rt60"] is not None else "-"]
            for n in ref.BAND_NAMES:
                d = r2[n]
                row += [-1 if d["rt60"] is None else f"{d['rt60']:.5f}",
                        d["method"] if d["method"] != "-" else "-"]
            w.writerow(row)
    print(f"wrote {len(files)} rows to {out.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
