"""Record a clap on the board and save it as a WAV.

Sends 'r' (wait for a clap) or 'f' (record now), waits for the capture,
then sends 'd' and reads the binary dump:
    DUMP <fs> <n> <sum>\r\n  <n int16 little-endian>  \r\nEND\r\n
<sum> is the sum of the samples as uint16, mod 2**32.

Prints a quick go/no-go check (clipping, decay range) and saves a plot.

Examples:
    python tools/uart_capture.py --port COM3 --room bedroom
    python tools/uart_capture.py --port COM3 --mode f --name noise
    python tools/uart_capture.py --port COM3 --mode d   # dump last capture again
"""
import argparse
import datetime as dt
import pathlib
import sys
import time
import wave

import numpy as np
import serial

ROOT = pathlib.Path(__file__).resolve().parents[1]
BLOCK = 160  # 10 ms at 16 kHz


def read_line(ser, deadline):
    while time.time() < deadline:
        line = ser.readline()
        if line:
            return line.decode("ascii", errors="replace").strip()
    raise TimeoutError("no answer from the board")


def wait_capture(ser, cmd, timeout):
    ser.write(cmd.encode())
    deadline = time.time() + timeout
    while True:
        line = read_line(ser, deadline)
        if line:
            print("board:", line)
        if line.startswith("captured"):
            # second line with noise/peak/range follows
            print("board:", read_line(ser, deadline))
            return
        if line.startswith(("timeout", "busy")):
            sys.exit("capture failed: " + line)


def read_dump(ser):
    for attempt in range(3):  # a byte can get lost right after opening the port
        ser.write(b"d")
        deadline = time.time() + 2
        try:
            while True:
                line = read_line(ser, deadline)
                if line.startswith("DUMP"):
                    break
                if line:  # RT60 results and cycle counts printed after the capture
                    print("board:", line)
                if line.startswith("no capture"):
                    sys.exit("board has no capture to dump")
            break
        except TimeoutError:
            if attempt == 2:
                raise
    deadline = time.time() + 10
    _, fs, n, chk = line.split()
    fs, n, chk = int(fs), int(n), int(chk)
    # Read in a loop: changing ser.timeout here would reconfigure the port on
    # Windows and drop bytes. 10 bits per byte on the wire, plus margin.
    end = time.time() + 2 * n * 10 / ser.baudrate + 3
    raw = bytearray()
    while len(raw) < 2 * n and time.time() < end:
        raw += ser.read(min(2 * n - len(raw), max(ser.in_waiting, 1)))
    raw = bytes(raw)
    if len(raw) != 2 * n:
        sys.exit(f"dump incomplete: {len(raw)} of {2 * n} bytes")
    if int(np.frombuffer(raw, "<u2").sum(dtype=np.uint64)) & 0xFFFFFFFF != chk:
        sys.exit("checksum mismatch: dump corrupted, try again")
    while read_line(ser, deadline) != "END":
        pass
    return fs, np.frombuffer(raw, "<i2").copy()


def save_wav(path, fs, x):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(fs)
        w.writeframes(x.astype("<i2").tobytes())


def analyse(fs, x):
    """Go/no-go numbers: clipping and decay range above the noise floor."""
    from scipy.signal import butter, sosfiltfilt

    clipped = int(np.sum((x == 32767) | (x == -32768)))
    # 100 Hz high-pass: removes DC and low-frequency drift/rumble, which
    # otherwise dominate the noise floor (RT60 bands start at 250 Hz).
    y = sosfiltfilt(butter(4, 100, "hp", fs=fs, output="sos"), x.astype(np.float64))
    nb = len(y) // BLOCK
    e = np.mean(y[: nb * BLOCK].reshape(nb, BLOCK) ** 2, axis=1)
    db = 10 * np.log10(np.maximum(e, 1e-12) / 32768.0**2)
    k = int(np.argmax(db))
    noise = float(np.median(db[int(0.9 * nb):]))  # last 10 %
    rng = db[k] - noise
    print(f"\nsamples {len(x)} at {fs} Hz = {len(x) / fs:.3f} s")
    print(f"peak |x| = {np.max(np.abs(x))}  clipped samples = {clipped}  dc = {np.mean(x):.0f}")
    print(f"peak block {db[k]:.1f} dBFS at {k * BLOCK / fs * 1000:.0f} ms, "
          f"noise floor (last 10 %) {noise:.1f} dBFS")
    print(f"decay range = {rng:.1f} dB  ->  "
          + ("OK for T20 (>= 35 dB)" if rng >= 35 else
             "OK only for T15 (>= 25 dB)" if rng >= 25 else "TOO LOW"))
    print("clipping:", "none" if clipped == 0 else f"{clipped} samples, raise the right shift")
    return db, noise


def plot(path, fs, x, db, noise):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    t = np.arange(len(x)) / fs
    tb = (np.arange(len(db)) + 0.5) * BLOCK / fs
    fig, (a1, a2) = plt.subplots(2, 1, sharex=True, figsize=(9, 6))
    a1.plot(t, x, lw=0.5)
    a1.set_ylabel("sample (int16)")
    a1.set_title(path.name)
    a2.plot(tb, db, lw=1)
    a2.axhline(noise, ls="--", c="gray", label="noise floor")
    a2.axhline(np.max(db) - 35, ls=":", c="red", label="peak - 35 dB")
    a2.set_ylabel("10 ms energy, >100 Hz (dBFS)")
    a2.set_xlabel("time (s)")
    a2.legend()
    fig.tight_layout()
    fig.savefig(path.with_suffix(".png"), dpi=120)
    plt.close(fig)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="COM3")
    ap.add_argument("--baud", type=int, default=230400)
    ap.add_argument("--mode", choices="rfd", default="r",
                    help="r = wait for clap, f = record now, d = only dump")
    ap.add_argument("--room", default="test", help="subfolder of data/recordings")
    ap.add_argument("--name", help="file name without .wav (default: timestamp)")
    ap.add_argument("--timeout", type=float, default=15, help="seconds to wait for a clap")
    a = ap.parse_args()

    name = a.name or dt.datetime.now().strftime("clap_%Y%m%d_%H%M%S")
    out = ROOT / "data" / "recordings" / a.room / f"{name}.wav"

    try:
        ser = serial.Serial(a.port, a.baud, timeout=0.5)
    except serial.SerialException as e:
        sys.exit(f"cannot open {a.port}: {e}\n"
                 "Is the VS Code Serial Monitor (or another terminal) still connected? Stop it first.")
    with ser:
        time.sleep(0.3)  # ST-LINK VCP settles after the port opens
        # The board may be in Stop 2: the first byte only wakes it (and is lost).
        ser.write(b"\n")
        time.sleep(0.2)
        ser.reset_input_buffer()
        if a.mode != "d":
            print("clap now!" if a.mode == "r" else "recording...")
            wait_capture(ser, a.mode, a.timeout)
        fs, x = read_dump(ser)

    save_wav(out, fs, x)
    db, noise = analyse(fs, x)
    plot(out, fs, x, db, noise)
    print(f"\nsaved {out.relative_to(ROOT)} and .png")


if __name__ == "__main__":
    main()
