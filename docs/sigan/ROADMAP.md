# SigAn roadmap

Ordered by value for the first real-hardware use.

## Next
1. **Hardware bring-up.** Run against the actual capture instrument, correct the SCPI profile from the transcript log, add the instrument's I/Q-mode commands if it is a signal analyser.
2. **Test robustness.** Make the timing-sensitive live tests tolerant of slow machines (longer waits, retry on first frame).
3. **Generator control (Keysight over LAN).** Frequency, power, waveform file load, RF on/off, with safety interlocks (RF off at start and exit, explicit confirm for power above a limit). Enables closed-loop tests with RadarSim waveforms.
4. **RCS target classification.** Estimate RCS from SNR with the radar equation (needs power, gain, losses as inputs) and classify against editable class tables.

## Then
5. Record and replay of live sessions (store frames, review offline).
6. More waveforms: FMCW, stepped frequency, phase-coded beyond Barker, with the matching processing chain.
7. Track history plot (range vs time, PPI/scope-style display).
8. Spectrum-analyser I/Q capture (Keysight VSA / PXA, R&S FSW I/Q), native SoapySDR / UHD drivers, HiSLIP and VXI-11 transports, Siglent scopes.
9. Plugin API for custom detectors and exporters.

## Productising
10. Licensing (node-locked key, offline verification).
11. RPM / AppImage packaging with desktop entry and icon (desktop files already exist in `packaging/`).
12. Signed releases, continuous integration (build + both test suites on every push).
13. Application manual with screenshots and a validation report (accuracy against RadarSim ground truth).
