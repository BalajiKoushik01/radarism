# SigAn architecture

```
analyzer/include/sigan/          header-only, no Qt
  capture.hpp     Field<T> with provenance (File | Estimated | Default | User | Unknown), Meta, Capture
  loaders.hpp     HDF5 / bin+JSON / SigMF / CSV / raw I/Q loaders, analytic signal
  estimate.hpp    pulse detection, PRI, waveform classification, replica builder
  process.hpp     matched filter, peaks, CFAR, range-Doppler, PSD  -> ProcResult
  report_html.hpp self-contained HTML report (SVG plots, PNG heat map)
  units.hpp       SI-suffix number parser
  demo_gen.hpp    synthetic bursts built with RadarSim's simulator
  live/
    transport.hpp TCP client / one-shot listen / fd, pipe, file
    scpi.hpp      SCPI client, IEEE 488.2 definite-length blocks, transcript log
    source.hpp    Source interface; Sim, Stream, Scope sources (Keysight, R&S, Tektronix, Rigol profiles)
    devices.hpp   driver list, *IDN? classifier, LAN discovery, rtl_tcp handshake
    source_spec.hpp factory from a SourceSpec
    mock_scope.hpp loopback SCPI scope for tests
    engine.hpp    LiveEngine (acquisition thread + analysis thread)
    tracker.hpp   multi-target alpha-beta tracker
gui_sigan/        Qt6 widgets + OpenGL (reuses RadarSim SeriesPlot and RdPlot)
apps/             sigan_cli, sigan_live_cli, sigan_demo
tests/            test_sigan, test_live
```

SigAn depends on RadarSim's `radar::` headers (FFT, matched filter, CFAR, waveforms, simulator, HDF5 export) and on nothing else of RadarSim at run time.

## Principles

- **Provenance on every parameter.** A value is never used without knowing where it came from; the GUI and report show it.
- **Same engine offline and live.** `analyze()` is the single processing chain; the live engine calls it on each window.
- **Core has no Qt.** The headers can be reused in a service, a CLI or another GUI.

## Offline flow

`load_any` -> `estimate_structure` (fills gaps, records notes) -> user overrides are layered on top -> `analyze` -> `ProcResult` -> GUI / report.

## Live flow

```
Source thread --(triggered: newest burst only; stream: ring buffer)--> analysis thread
  estimate on first good window, then lock PRI / tau / waveform
  analyze(window) -> detections (sidelobes removed) -> Tracker -> LiveFrame
GUI timer (80 ms) polls the newest frame; display keeps zoom
```

Design decisions: slow analysis never blocks acquisition (latest-wins, with a dropped counter); a stream without a trigger has no absolute range zero, so ranges are pinned to the strongest return and the report says so; the source is opened inside the thread so a dead instrument cannot freeze the GUI.

## Adding an instrument profile

1. Add the model families to `classify_idn` and a `DriverInfo` entry in `devices.hpp` (this is what the GUI lists).
2. Implement the acquisition steps in `ScopeSource::next` for a new `ScopeProfile` value (arm, wait for completion, read scaling, read data as a definite-length block), and add the commands to `MockScope` so a loopback test covers it.

## Tests

`test_sigan`: blind LFM estimate with range-Doppler, Barker recognition, RadarSim HDF5 with stored reference, ci16 and SigMF loading, CPI-map-only, unit parsing.
`test_live`: tracker, simulator engine, Keysight and R&S profiles against the mock scope, TCP I/Q stream with relative range, connection-failure reporting.
