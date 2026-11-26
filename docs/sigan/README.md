# SigAn: radar signal analyser

SigAn is a companion to RadarSim. RadarSim *generates* radar signals; SigAn *analyses* them, from a saved file or live from lab hardware.
It is C++20 with a Qt6 GUI, runs on Linux (developed on Rocky Linux 9), and reuses RadarSim's header-only DSP core.

| | |
|---|---|
| Version | 0.3.0 |
| Inputs | RadarSim HDF5, binary + JSON sidecar, SigMF, CSV, raw I/Q (cf32, ci16, ci8, cu8) |
| Live sources | Keysight, Rohde & Schwarz, Tektronix and Rigol oscilloscopes (LAN or USB, SCPI), RTL-SDR (rtl_tcp), raw I/Q streams (TCP, file, pipe), built-in simulator; network scan and auto-detection |
| Output | GUI plots, HTML report (inline SVG plots, optional screenshots), JSON, session files |

## What it does

1. **Loads** a capture and reads every parameter the file contains.
2. **Estimates** what the file does not say (PRI, pulse width, bandwidth, waveform type), and marks each value as *from file*, *estimated*, *default* or *entered by you*. Nothing is guessed silently.
3. **Processes**: matched filtering of every pulse, non-coherent integration, peak detection with sidelobe flagging, 1-D CA-CFAR, Doppler processing with 2-D CFAR, velocity from the carrier.
4. **Shows** time-domain I/Q and power, spectrum (Welch PSD, 99 % bandwidth), range profile with markers and CFAR threshold, range-Doppler map, and a tracks table (live mode).
5. **Reports**: one self-contained HTML file with every number, every assumption and the plots.

## Quick start

```bash
# build (inside the RadarSim checkout, GUI on)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRADARSIM_BUILD_GUI=ON
cmake --build build -j"$(nproc)"
ctest --test-dir build            # SigAn adds two suites: sigan, sigan_live

# make sample captures and analyse one
./build/sigan_demo ~/sigan_demo
./build/sigan_cli ~/sigan_demo/burst_lfm.bin --out report.html

# open the GUI (a connect window appears first; Cancel it to open files)
./build/sigan_gui ~/sigan_demo/burst_lfm.bin
```

More: [User guide](USER_GUIDE.md) · [Live hardware](LIVE.md) · [Architecture](ARCHITECTURE.md) · [Roadmap](ROADMAP.md)

## Executables

| Target | Purpose |
|---|---|
| `sigan_gui` | Qt GUI: file analysis and live mode |
| `sigan_cli` | Batch analysis, writes an HTML report and optional JSON |
| `sigan_live_cli` | Headless live analysis, one line per frame (good for bring-up) |
| `sigan_demo` | Writes sample captures (single pulse, LFM burst, Barker burst, CPI map) |
| `test_sigan`, `test_live` | GoogleTest suites (6 offline cases, 12 live cases) |

## Status and honest limits

- Verified: offline analysis on RadarSim output and synthetic bursts; live pipeline against a built-in simulator, **mock** instruments (Keysight, R&S, Tektronix and Rigol command sets, rtl_tcp) and a TCP I/Q stream.
- **Not yet verified on real instruments.** The command sets were written from vendor manuals. Expect to adjust on first contact; the transcript log (`--log`) shows exactly what the instrument said.
- A signal generator only outputs signals. To analyse live you need a capture device (scope, signal analyser in I/Q mode, SDR, digitizer) on its output.
- A free-running I/Q stream has no trigger, so ranges are *relative* (the strongest return is pinned to 0 m). Absolute range needs a triggered scope.
- Not built yet: RCS-based classification, generator control, licensing. See the [roadmap](ROADMAP.md).
