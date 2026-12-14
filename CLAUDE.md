# Room-Acoustics Meter (Embedded Systems mini project)

RT60 meter on a NUCLEO-L476RG + PBL shield: a hand clap is captured from the onboard
PDM mic (DFSDM1 + circular DMA, 16 kHz, 1.5 s), then RT60 is computed by two algorithms
on the same buffer: (1) integer envelope, broadband T20; (2) CMSIS-DSP STFT, octave bands,
Schroeder integration, least-squares fit. Result goes to the LED matrix and UART.

**Full project guide (source of truth for design, phases, grading):**
https://claude.ai/artifact/VXtvcaQvR7mzM2PsbrKWTc (a Claude Doc, read it with the docs `read` tool).

## Deadlines and grading

- Submit on Moodle by **23 Dec 2026** (hard deadline 24 Dec 23:59): working demo, DWT cycle
  profiling of both algorithms, energy estimate (active vs sleep), report of at most 1.5 pages with
  two code snippets of 12 lines or fewer, video of at most 1 minute, zip of core C files.
- **The report must be written by the user.** The brief says LLM-generated text earns no points.
  Help with figures, tables, data and checking numbers, not with report prose.
- Bonus items to make visible: own application, CMSIS-DSP (not in any lab), DFSDM + DMA,
  measured current-vs-frequency sweep (multimeter on JP6/IDD).

## Status (as of 14 Dec 2026)

Project started 14 Dec, about 6 days behind the guide's plan. Compressed timeline:

| Date | Work |
|---|---|
| Mon 14 | Phase 0 (done, see below) |
| Tue 15 | Phase 1: mic bring-up, clap dump to WAV (go/no-go: 16 kHz, no clipping, at least 35 dB decay) |
| Wed 16 | Phases 2–3: Python reference + synthetic decays, algorithm 1 in `core/` on host |
| Thu 17 | Algorithm 2 (CMSIS-DSP) on host, tests match Python |
| Fri 18 | Phase 4: full pipeline on the board |
| Sat 19 | Sleep/Stop 2 loop + DWT profiling |
| Sun 20 | 3 rooms measured + current sweep |
| Mon 21 | User writes report |
| Tue 22 | Video, zip, checklist |
| Wed 23 | Submit |

**Agreed cuts:** phone cross-recordings, two-clock runtime switch, -O0 vs -O2 comparison,
most UART commands (keep `d` = dump buffer), README GIF; 3 rooms instead of 5. If algorithm 2 slips,
fall back to broadband Schroeder without FFT bands. Keep CMSIS-DSP and the current sweep.

**Open items:** nothing committed yet (ask before committing or pushing). pyserial is not
installed (`pip install -r tools/requirements.txt`). Boot banner not yet verified on hardware:
no board was connected during Phase 0.

## Phase 0 (done)

- `firmware/` is a copy of `C:\EmbeddedSystems\Exercises\LAB00_HelloWorld\LAB00_SelfTest`, renamed
  to `RoomAcoustics` (ioc, CMake project name). Self-test/barchart code removed.
  `docs/reference/selftest/test_mics.c` and `test_matrix.c` are kept as reference for mic/LED-matrix code.
- `RoomAcoustics.ioc` was edited by hand, then code regenerated with CubeMX headless
  (`%LOCALAPPDATA%\Programs\STM32CubeMX\STM32CubeMX.exe -q <script>` with
  `config load <ioc>` / `project generate` / `exit`):
  - DFSDM Filter0 and Filter1: Sinc4, FOSR 125, IOSR 1; channels 3/4 right shift 0x0C; divider 40.
    80 MHz / 40 = 2 MHz PDM, 2 MHz / 125 = 16.000 kHz. Right shift 12 is unverified: check the clap
    peak fits int16 and the DFSDM saturation flag stays clear. DMA data is int32 with the sample in bits 31:8.
  - USART2 (ST-LINK VCP) at 230400 baud (VS Code Serial Monitor tops out at 250000; dump of 48 KB takes ~2 s).
  - RTC on LSI, AsynchPrediv 127 / SynchPrediv 249 (1 Hz ck_spre), RTC_WKUP_IRQn enabled.
    The wakeup timer is NOT started in `MX_RTC_Init`; `power.c` must start it (5 s Stop 2 idle).
  - PC13 (BTN_UP) changed in the CubeMX GUI to GPIO_EXTI13, falling edge (buttons are active-low),
    no pull, EXTI15_10_IRQn enabled: wakes Stop 2 on button press.
  - ADC1, I2C1, UART4 and SPI2 (LED matrix) left as in SelfTest.
- `firmware/App/`: `app.c` (`app_init()` / `app_loop()` called from main.c USER CODE blocks),
  `config.h` (FS_HZ, block and capture sizes), `profile.h` (DWT PROF_INIT/START/STOP).
  `app_init()` prints `boot ok`, SYSCLK, PDM clock and computed fs, and checks `arm_rfft_fast_init_f32(256)`.
- CMSIS-DSP is a git submodule at `firmware/third_party/CMSIS-DSP`, pinned to **v1.16.2**, built as
  the `cmsis_dsp` static lib in `firmware/CMakeLists.txt` (TransformFunctions, CommonTables,
  ComplexMath, BasicMath; ARM_MATH_CM4).
- Release builds use **-O2** via `target_compile_options` in `firmware/CMakeLists.txt` (the toolchain
  file still says -Os, since CubeMX may regenerate it). Builds currently use about 110 KB flash: `arm_rfft_fast_init_f32`
  pulls in tables for all FFT sizes; `arm_rfft_fast_init_256_f32` would trim it.

## Phase 1 (in progress)

- `App/src/mic.c`: DFSDM Filter0 + circular DMA (2 x 160 int32), noise warm-up 0.3 s, trigger at
  noise + 20 dB, 5 pre-trigger blocks, capture buffer used as a ring then rotated. UART commands in
  `app.c`: `r` record on clap, `f` record now, `d` dump (`DUMP fs n sum` + int16 LE + `END`).
- `tools/uart_capture.py` drives r/f/d, saves WAV + PNG to `data/recordings/<room>/`, prints
  go/no-go. On Windows never change `ser.timeout` mid-transfer (pyserial reconfigures the port and drops bytes).
- First result (quiet clap in a library, 14 Dec): fs measured 15999.8 Hz, no clipping, peak only
  -29 dBFS (5171), right shift 12 has ~16 dB headroom. Raw noise floor is dominated by low-frequency
  drift/DC wander: a 100 Hz high-pass adds ~8 dB of decay range (24.8 -> 33.0 dB).
  **Algorithm 1 needs a DC/high-pass step too** (algorithm 2's bands start at 250 Hz anyway).

## Phase 2 (reference done, real-room check pending)

- `tools/synth_decay.py` -> `data/synthetic/*.wav` + `manifest.csv` (uniform RT60 0.3–2.5 s at SNR
  45/60, one with LF drift, two with per-band RT60). `tools/reference_rt60.py` = float64 spec of both
  algorithms (exact steps in its docstring; the C core must follow it). `--check` compares broadband
  with the manifest; `--plot` saves envelope + Schroeder curves.
- Single decays scatter per band as ISO 3382-2 predicts (sd ~0.88 T sqrt(2.52/(B T)), ~19 % at
  250 Hz / 0.3 s), so per-band accuracy is checked as bias over 20 decays: `tools/validate_synthetic.py`
  -> `data/measurements/synthetic_validation.csv`. Result: all biases < 3 %; alg 2 broadband sd
  ~1.2 % vs alg 1 ~2 % (report argument: alg 2 tighter).
- Library clap (quiet, ~1 m): direct sound drops 20 dB in 20 ms, reverberant tail only ~10 dB above
  noise -> RT60 meaningless. Real recordings need a loud clap 2–3 m from the board.

## Phase 3 (done, 14 Dec)

- `core/`: `rt60.h` API, `ilog2_db.c` (Q8 dB, CLZ + 17-entry LUT + interpolation, max err 0.004 dB),
  `rt60_simple.c` (alg 1, integer), `stft_bands.c` (CMSIS rfft 256, `arm_rfft_fast_init_256_f32`),
  `schroeder.c`, `linfit.c`, internal `rt60_internal.h`. Big buffers static (board stack is 1 KB).
- Host build (MSYS2 gcc at `C:\msys64\ucrt64\bin`; put it on PATH only for the build, its Python
  shadows the real one): `cmake -S host -B host/build -G Ninja -DCMAKE_C_COMPILER=gcc`,
  `cmake --build host/build`, `ctest --test-dir host/build --output-on-failure`. Host CMSIS-DSP uses
  single source files (bundle files fail to link with MinGW) and `__GNUC_PYTHON__`.
- `tools/make_expected.py` -> `host/tests/expected.csv`; re-run after new recordings. C vs Python:
  alg 1 max 0.28 %, alg 2 < 0.01 %.
- Firmware links `core/` and runs both algorithms after each capture with DWT timing (done early from
  Phase 4). First numbers (80 MHz, -O2): alg 1 278,804 cycles (3.5 ms); alg 2 STFT 4,869,208 +
  Schroeder/fit 300,118 = 5,169,326 (65 ms). Flash 42 KB, RAM 65 KB.

## Phase 4 (display + buttons, 14 Dec, needs a visual check)

- LED "matrix" is 4 columns x 3 rows red/green (bit x + 4*y, y = 0 assumed top; red+green = amber).
  Frame: 24 bits red then green over SPI2, latch on MATRIX_RCK (from LAB00 test_matrix / LAB09 golf).
- `core/rating.c` (host test `test_rating`): classes dry < 0.3 s, good < 0.6, lively < 1.0, echoey;
  broadband RT60 = alg 2 bb if ok, else alg 1. Bar view = one LED per 0.1 s filled from bottom left,
  colour green good / amber dry+lively / red echoey; band view = columns 500/1k/2k/4k, height 1-3,
  low-confidence bands blink, no result = blinking red bottom pixel/row. `RATING_FLIP_Y` if upside down.
- `App/display.c`: non-blocking, listen animation (amber dot round the edge), 3 s red blink on
  timeout, result held 60 s then off. BTN_UP (EXTI, 250 ms debounce) starts a measurement,
  BTN_DOWN (polled) or UART `v` switches bar/band view. UART prints a `rating:` line.

## Phase 5 (low power, 14 Dec)

- `App/power.c`: main loop ends in `power_idle(idle)`. Awake = Sleep (WFI, wakes on SysTick/DMA);
  idle (mic IDLE/READY, display off) and no UART byte for 30 s -> Stop 2. Wake-ups: BTN_UP (PC13
  EXTI), RTC wake-up every 5 s (10 ms LED_1 flash, back to Stop 2; timer started in `power_init`),
  UART RX via EXTI3 on PA3 (unmasked only in Stop 2; the waking byte is lost, so hosts send `\n`
  first, `uart_capture.py` does). After wake: `SystemClock_Config()` + `HAL_ResumeTick()`;
  `uwTick` is advanced by the Stop 2 time read from the RTC. UART `p` prints awake/stop ms + wake counts.
- Verified: Stop 2 after 30 s, RTC and UART wakes, fs 15999.5 Hz and same cycle counts after wake.
- Flash with `mode=UR` (connect under reset): SWD cannot attach while the chip is in Stop 2.
- To do: current measurements on JP6 (run 80 MHz, Sleep listening, Stop 2) for the energy estimate.

## Conventions

- Generated code (`Core/`, `Drivers/`, `cmake/`) only gets short calls inside `USER CODE` blocks;
  application code goes in `firmware/App/`, algorithms in `core/`.
- `core/` is portable C99 with no HAL includes; it is built for the board and for the PC (`host/`).
- Planned App files: `app.c` (state machine IDLE/LISTEN/CAPTURE/PROCESS/DISPLAY), `mic.c`, `power.c`,
  `display.c`, `uart_cli.c`. Planned core files: `rt60.h`, `core_config.h`, `ilog2_db.c`,
  `rt60_simple.c`, `stft_bands.c`, `schroeder.c`, `linfit.c`, `rating.c`.
- Hardware constraints: DFSDM stops in Stop mode, so listening uses Sleep (WFI + DMA) and Stop 2 is
  only for idle. Re-run `SystemClock_Config()` after Stop 2. If SYSCLK changes, recompute the
  DFSDM divider (80→40, 48→24, 16→8, 4→2) to keep 2 MHz PDM.

## Build and flash

Toolchain: STM32CubeCLT 1.22.0 at `C:\ST\STM32CubeCLT_1.22.0` (arm-none-eabi-gcc, cmake, ninja,
STM32_Programmer_CLI all on PATH).

```
cd firmware
cmake --preset Release
cmake --build --preset Release
STM32_Programmer_CLI -c port=SWD mode=UR -w build/Release/RoomAcoustics.elf -v -rst
```

UART: ST-LINK virtual COM port, 230400 8N1.

## Environment notes

- Windows 11; shell tools are PowerShell 5.1 and Git Bash. Generated files use CRLF line endings.
- Labs repo is `C:\EmbeddedSystems` (separate git repo); `MiniProject/` is in its `.gitignore`.
- GitHub remote: `https://github.com/aapaul29/-room-acoustics-meter.git` (note the leading dash).
  `gh` CLI is not logged in.
