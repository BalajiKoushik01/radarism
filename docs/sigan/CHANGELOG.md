# SigAn changelog

## 0.3.0
- Hardware layer: driver list in the connect window (Keysight, Rohde & Schwarz, Tektronix, Rigol scopes; RTL-SDR via rtl_tcp; raw I/Q over TCP, file or pipe; simulator).
- Network scan finds SCPI instruments and picks the driver from `*IDN?`.
- Test connection identifies the instrument, switches to the matching driver, and explains when the device is a signal generator, AWG or spectrum analyser (output-only or not yet supported).
- CLI: `--scan`, `--auto HOST`, `--rtl HOST`, `--profile keysight|rs|tek|rigol`.
- Fix: relative ranges of free-running streams are no longer wrapped; the capture is re-cut so the strongest return sits mid-PRI (a target pair could be split by the segment edge).
- Tests: 12 live cases (was 6).

## 0.2.0
- Live mode: Keysight and Rohde & Schwarz oscilloscopes over LAN (SCPI), raw I/Q streams (TCP, file, pipe), built-in simulator.
- Connect window with address check, `*IDN?` test, and simulator fallback.
- Live engine with locked parameters, dropped-burst counter, multi-target tracker, Tracks tab.
- `sigan_live_cli` for headless bring-up with SCPI transcript log.
- Fix: blind PRI estimation lost lock on long records.
- Plots keep zoom between live updates.

## 0.1.0
- Offline analysis: RadarSim HDF5, bin + JSON, SigMF, CSV, raw I/Q.
- Estimation with provenance, matched filtering, peaks with sidelobe flag, CA-CFAR, range-Doppler with 2-D CFAR, spectrum.
- Qt GUI, HTML report with screenshots, session files, `sigan_cli`, `sigan_demo`.
