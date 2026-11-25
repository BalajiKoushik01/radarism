# SigAn user guide

## 1. Analysing a file

### GUI
Run `sigan_gui`. In the connect window press **Cancel**, then **File > Open** (Ctrl+O) or drop a file on the window.

- If the file has no sample rate, SigAn asks for it (suffixes allowed: `10M`, `2.5e6`).
- The left panel lists every signal parameter with its origin: *from file* (green), *entered by user* (blue), *estimated* (yellow), *default (assumed)* (red).
- Edit any value and press **Analyse again** (Ctrl+Enter). Edited values become *entered by user* and override file values and estimates. Clear a box to go back to the file value or the estimate.
- **File > Save HTML report** embeds screenshots of every plot. **File > Save session** stores your overrides and options as a `.sigan` JSON file.

### Tabs
| Tab | Shows |
|---|---|
| Overview | Summary, range-profile peaks, range-Doppler detections, list of assumptions and warnings |
| Time domain | I/Q and power vs time, detected pulse starts marked |
| Spectrum | Welch power spectral density |
| Range profile | First pulse and integrated profile, CFAR threshold, peak markers |
| Range-Doppler | Map from slow-time FFT; hover for range, velocity, power |
| Tracks | Live mode: tentative and confirmed tracks |

Plots: scroll to zoom, drag to pan, double-click to reset.

### Command line
```bash
sigan_cli capture.bin --fs 10M --fc 10G --out report.html --json result.json
sigan_cli capture.iq --format ci16 --fs 25M --ask      # asks for anything still missing
```

| Option | Meaning |
|---|---|
| `--fs --fc --pri --tau --bw` | Known parameters (SI suffixes k, M, G, m, u, n) |
| `--wf cw\|pulse\|lfm\|barker\|frank`, `--code-len N` | Force waveform type |
| `--format cf32\|ci16\|ci8\|cu8\|...` | Raw file layout |
| `--t0-samples N`, `--t0-time T`, `--t0 first-pulse` | Where range zero is (default: sample 0) |
| `--pfa`, `--rd-pfa` | CFAR false-alarm probability (1-D, 2-D) |
| `--peak-db`, `--window none\|hamming\|hann`, `--max-pulses N` | Detection threshold, matched-filter window, pulse limit |
| `--ask` | Prompt for missing values, offering defaults |
| `--quiet` | Only write outputs |

## 2. Range zero

Range is `(bin - t0) * c / (2 fs)`. By default SigAn assumes the capture starts at the transmit instant (t0 = 0) and says so. If your trigger is elsewhere, give `--t0-samples`, `--t0-time` or `--t0 first-pulse`, or edit **Range zero** in the GUI. A wrong t0 shifts all ranges by a constant.

## 3. How the estimates work

| Quantity | Method |
|---|---|
| Pulse positions / width | Envelope threshold, then maximum-likelihood step-edge refinement |
| PRI | FFT autocorrelation of the power envelope, stepped out through multiples of the period, then least-squares refinement from pulse-edge pairs |
| Waveform | Template matching: pulse, LFM, Barker, Frank |
| LFM centre frequency | Assumed 0 Hz (a centre offset cannot be separated from a timing shift; stated in the report) |
| Velocity | From Doppler and the carrier. Without a carrier the velocity axis is **not valid** and the GUI says so |

## 4. Files RadarSim produces

HDF5 files keep the clean reference, so SigAn uses the true matched-filter replica and shows the stored truth next to its own result. A CPI map alone (no raw samples) is shown as a range-Doppler map.
