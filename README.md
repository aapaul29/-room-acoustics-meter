# Room-Acoustics Meter

Handheld RT60 (reverberation time) meter on the NUCLEO-L476RG with the PBL shield.
A hand clap is recorded through the onboard PDM microphone (DFSDM1 + DMA, 16 kHz,
1.5 s capture) and RT60 is computed by two algorithms:

1. Integer envelope, broadband T20
2. CMSIS-DSP STFT, octave bands, Schroeder integration and least-squares fit

## Layout

| Folder | Contents |
|---|---|
| `firmware/` | STM32CubeMX CMake project (`RoomAcoustics.ioc`), `App/` application code |
| `firmware/third_party/CMSIS-DSP` | git submodule, pinned to v1.16.2 |
| `core/` | portable C algorithms (no HAL), shared by firmware and host |
| `host/` | PC build of `core/` + tests |
| `tools/` | Python reference implementation, synthetic decays, UART capture |
| `data/` | recordings, measurements, synthetic test files |
| `docs/` | report and video |

## Build

```
git clone --recurse-submodules <repo-url>
cd firmware
cmake --preset Release
cmake --build --preset Release
```

Requires STM32CubeCLT (arm-none-eabi-gcc, CMake, Ninja). Release builds use `-O2`.

## Firmware configuration

| Item | Value |
|---|---|
| SYSCLK | 80 MHz (MSI 4 MHz -> PLL) |
| PDM clock | 80 MHz / 40 = 2 MHz on PC2 |
| DFSDM filter | Sinc4, FOSR 125, IOSR 1, right shift 12 -> 16.000 kHz |
| UART | USART2 (ST-LINK VCP), 230400 baud |
| RTC | LSI, 1 Hz ck_spre, wakeup timer for Stop 2 idle |
