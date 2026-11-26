# Live mode

## Signal path

```
radar / signal generator --> capture device --> SigAn
                             (scope, analyser in I/Q mode, SDR, digitizer)
```

A signal generator **only outputs** signals; it cannot be read back. Put a capture device on its output (through suitable attenuation) and connect SigAn to that device.

## Supported hardware

| Hardware | Connection | Verification |
|---|---|---|
| Keysight oscilloscope (Infiniium, InfiniiVision, UXR/MXR/EXR) | LAN SCPI socket (5025), USB-TMC | mock scope |
| Rohde & Schwarz oscilloscope (RTO, RTP, RTE, RTB, MXO) | LAN (5025), USB-TMC | mock scope |
| Tektronix oscilloscope (MSO/DPO 4/5/6, TDS) | LAN (4000 raw socket, or 5025), USB-TMC | mock scope |
| Rigol oscilloscope (DS, MSO, DHO) | LAN (5555), USB-TMC | mock scope |
| RTL-SDR dongle | `rtl_tcp` over TCP (1234), up to about 2.4 MS/s | mock rtl_tcp |
| Any SDR or digitizer with a TCP/file/pipe I/Q output | TCP connect, TCP listen, file, FIFO, stdin | tested |
| Built-in simulator | none | tested |

Recognised but not capturable (SigAn says so and offers the simulator): signal generators (Keysight MXG/EXG/PSG, R&S SMW/SMB/SMA/SGS, Rigol DG), arbitrary waveform generators, spectrum / signal analysers, network analysers.
Not yet available: I/Q capture from spectrum analysers, UHD / SoapySDR native drivers, HiSLIP / VXI-11 / VISA transports. See the [roadmap](ROADMAP.md).

## Connect window

Start `sigan_gui` (or **Live > Connect**, Ctrl+L):

1. **Hardware**: choose from the drivers above.
2. **Scan network** (scopes over LAN): probes the local subnet for open SCPI sockets, asks each for `*IDN?`, lists what it finds, and selects the matching driver for the one you pick.
3. **Test connection** validates the address, connects, identifies the instrument, and switches to the right driver if you picked the wrong one. If the device is a generator or analyser it explains why it cannot be captured.
4. **Connect** runs the same test first. If the hardware is not usable you are offered the simulator.

| Setting | Meaning |
|---|---|
| Connection | LAN (SCPI socket) or USB (`/dev/usbtmc0`) |
| I / Q channel | Scope channels carrying I and Q. Q = 0 means one real IF/RF channel (converted to I/Q using the IF frequency) |
| Record length | Points per acquisition; 0 keeps the instrument's setting |
| Radar carrier fc | The capture device does not know it; needed for velocity |
| Sample rate | Streams and SDR; a raw stream has no header |
| Tuner frequency / gain | RTL-SDR only. A dongle tunes up to about 1.7 GHz, so for an X-band radar put a down-converter in front and enter its IF here; fc stays the radar carrier |

## Behaviour

- **Triggered** (scope): every acquisition starts at the transmit instant, so range is absolute and targets are tracked.
- **Free-running stream**: no trigger, so the strongest return is pinned to 0 m and all ranges are relative. SigAn adds a note to the report. Use a triggered scope when you need absolute range.
- Parameters (PRI, pulse width, waveform) are estimated on the first good window, then locked. Edit a value and press **Analyse again**, or use **Live > Re-estimate parameters**, to change them.
- If analysis is slower than acquisition, only the newest burst is analysed; skipped bursts are counted (`dropped` in the status bar). The display updates about 10 times per second and keeps your zoom.
- Tracker: alpha-beta filter, range gate 150 m (widened to 8 range cells for narrow bandwidths), velocity gate 4 m/s, confirmed after 3 hits in 5 updates, dropped after 5 misses. Range sidelobes of strong targets are suppressed before tracking.

## Command-line bring-up

```bash
sigan_live_cli --scan                       # list SCPI instruments on the local subnet (or: --scan 10.0.0.5,10.0.0.6)
sigan_live_cli --auto 192.168.0.10 --ch-i 1 --ch-q 2 --fc 10G     # identify the instrument and pick the driver
sigan_live_cli --rtl 192.168.0.20 --fs 2.4M --fc 10G --gain 30    # RTL-SDR via rtl_tcp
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

| | Keysight (Infiniium style) | Rohde & Schwarz | Tektronix | Rigol |
|---|---|---|---|---|
| Single acquisition | `:DIGitize` then `*OPC?` | `SINGle` then `*OPC?` | `ACQuire:STOPAfter SEQuence`, `ACQuire:STATE RUN`, `*OPC?` | `:SINGle`, poll `:TRIGger:STATus?` until STOP |
| Scaling | `:WAVeform:PREamble?`, volts = (raw - yref) * yinc + yorig | `ACQuire:SRATe?` | `WFMOutpre:XINcr? YMUlt? YOFf? YZEro?`, volts = (raw - YOF) * YMU + YZE | `:WAVeform:PREamble?`, volts = (raw - yorigin - yreference) * yinc |
| Data | `:WAVeform:DATA?`, 16-bit WORD | `CHANnelN:WAVeform1:DATA?`, REAL,32 little-endian | `CURVe?`, 16-bit signed little-endian | `:WAVeform:DATA?`, 16-bit unsigned (one read, up to about 125k points) |

These were written from the manuals and tested against mock instruments only. If a command is rejected, send the `--log` transcript; the profile is a few lines to correct.

## Troubleshooting

| Symptom | Check |
|---|---|
| "No answer from host:port" | Cable, address, subnet; the instrument's LAN/SCPI socket server enabled; firewall |
| Port open but no `*IDN?` reply | Wrong port (SCPI sockets are usually 5025); an HiSLIP-only setting |
| Peaks at wrong range | Trigger not at transmit instant: set Range zero; or a free-running stream (relative ranges by design) |
| Velocity looks wrong | Carrier frequency missing or wrong |
| `dropped` keeps rising | Reduce record length or window pulses |
