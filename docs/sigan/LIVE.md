# Live mode

## Signal path

```
radar / signal generator --> capture device --> SigAn
                             (scope, analyser in I/Q mode, SDR, digitizer)
```

A signal generator **only outputs** signals; it cannot be read back. Put a capture device on its output (through suitable attenuation) and connect SigAn to that device.

## Connect window

Start `sigan_gui` (or **Live > Connect**, Ctrl+L):

1. Choose the source: oscilloscope over LAN or USB-TMC, I/Q stream (TCP connect, TCP listen, file or pipe), or the simulator.
2. **Test connection** validates the address and asks the instrument for `*IDN?`. Green shows the instrument name; red explains the likely cause.
3. **Connect** tests first. If the hardware is not reachable you are offered the simulator.

| Setting | Meaning |
|---|---|
| Instrument family | Keysight / Agilent / Infiniium, or Rohde & Schwarz |
| I / Q channel | Scope channels carrying I and Q. Q = 0 means one real IF/RF channel (converted to I/Q using the IF frequency) |
| Record length | Points per acquisition; 0 keeps the instrument's setting |
| Radar carrier fc | The scope does not know it; needed for velocity |
| Sample rate | Streams only; a raw stream has no header |

## Behaviour

- **Triggered** (scope): every acquisition starts at the transmit instant, so range is absolute and targets are tracked.
- **Free-running stream**: no trigger, so the strongest return is pinned to 0 m and all ranges are relative. SigAn adds a note to the report. Use a triggered scope when you need absolute range.
- Parameters (PRI, pulse width, waveform) are estimated on the first good window, then locked. Edit a value and press **Analyse again**, or use **Live > Re-estimate parameters**, to change them.
- If analysis is slower than acquisition, only the newest burst is analysed; skipped bursts are counted (`dropped` in the status bar). The display updates about 10 times per second and keeps your zoom.
- Tracker: alpha-beta filter, range gate 150 m (widened to 8 range cells for narrow bandwidths), velocity gate 4 m/s, confirmed after 3 hits in 5 updates, dropped after 5 misses. Range sidelobes of strong targets are suppressed before tracking.

## Command-line bring-up

```bash
# test the instrument link first; the log records every command and reply
sigan_live_cli --scpi 192.168.0.10 --profile keysight --ch-i 1 --ch-q 2 --fc 10G --log ~/scpi.txt --frames 3
sigan_live_cli --scpi 192.168.0.10 --profile rs      --ch-i 1 --ch-q 2 --fc 10G --log ~/scpi.txt --frames 3
sigan_live_cli --usbtmc /dev/usbtmc0 --ch-i 1 --ch-q 0 --if-hz 100M --fc 10G
sigan_live_cli --tcp-connect 10.0.0.5:5555 --format ci16 --fs 25M --fc 10G
sigan_live_cli --file capture.iq --format cf32 --fs 10M          # '-' reads stdin
sigan_live_cli --sim 0 --frames 20                               # no hardware
```

Other options: `--pri --tau --bw` (known values), `--window N` pulses per analysis window (default 64), `--interval MS` minimum frame period, `--ref-range M`, `--seconds S`, `--frames N`.

## SCPI profiles

| | Keysight (Infiniium style) | Rohde & Schwarz |
|---|---|---|
| Single acquisition | `:DIGitize` then `*OPC?` | `SINGle` then `*OPC?` |
| Scaling | `:WAVeform:PREamble?`, volts = (raw - yref) * yinc + yorig | `ACQuire:SRATe?` |
| Data | `:WAVeform:DATA?`, 16-bit WORD | `CHANnelN:WAVeform1:DATA?`, REAL,32 little-endian |

These were written from the manuals and tested against a mock scope only. If a command is rejected, send the `--log` transcript; the profile is a few lines to correct.

## Troubleshooting

| Symptom | Check |
|---|---|
| "No answer from host:port" | Cable, address, subnet; the instrument's LAN/SCPI socket server enabled; firewall |
| Port open but no `*IDN?` reply | Wrong port (SCPI sockets are usually 5025); an HiSLIP-only setting |
| Peaks at wrong range | Trigger not at transmit instant: set Range zero; or a free-running stream (relative ranges by design) |
| Velocity looks wrong | Carrier frequency missing or wrong |
| `dropped` keeps rising | Reduce record length or window pulses |
