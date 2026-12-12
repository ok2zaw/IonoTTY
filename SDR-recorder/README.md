# Recording RTTY traffic with a Red Pitaya STEMlab 125-14

*English · [Česky](README.cs.md)*

A set of scripts that records up to 8 band segments at once from a Red Pitaya
running Pavel Demin's
[SDR receiver compatible with HPSDR](https://pavel-demin.github.io/red-pitaya-notes/sdr-receiver-hpsdr/)
and stores them as hourly IQ files.

The recordings serve as real-world test material for the [IonoTTY](../README.md)
decoder: audio for any station in the band can be produced from an IQ file at
any time, and the decoder can be tried on it again and again (see `WAV-test/`).

Download: save the whole `SDR-recorder` folder (all files below) into one folder on your PC.

| File | Purpose |
|---|---|
| `rtty_rec.py` | the recorder: headless HPSDR client, tunes the receivers, writes hourly WAV files |
| `config.toml` | settings: IP, sample rate, output folder, bands (ranges) |
| `preview.py` | web spectrum and waterfall preview (loaded by the recorder) |
| `hdsdr_convert.py` | converts a recording to 16 bit / 24 bit extensible / float for HDSDR and other programs |
| `iq2audio.py` | turns an IQ recording into an SSB audio WAV for fldigi / MMTTY / your own decoder |
| `fake_hermes.py` | Red Pitaya simulator, lets you try everything without hardware |
| `install_task.ps1` | Windows: registers a permanent background task (Task Scheduler) |
| `start_rtty_rec.bat` | Windows: manual start in a console window |
| `rtty-rec.service` | sample systemd service for continuous running on Linux |

Comments in the scripts and the log messages are in Czech (without diacritics).

## How it works

Demin's application emulates a Hermes board with **8 receivers (DDC)**, 0 to 61.44 MHz,
48 / 96 / 192 kS/s IQ output, HPSDR Protocol 1 (Metis, UDP port 1024).
`rtty_rec.py` behaves like a client (PowerSDR, Quisk…) but displays nothing:
it tunes the receivers to the given frequencies and each receiver writes to its own file.

Default bands (IARU Region 1, RTTY/digital segments), each covering ±24 kHz:

| Receiver | Centre | Coverage |
|---|---|---|
| 80m | 3585 kHz | 3561 – 3609 kHz |
| 40m | 7045 kHz | 7021 – 7069 kHz |
| 20m | 14085 kHz | 14061 – 14109 kHz |
| 15m | 21090 kHz | 21066 – 21114 kHz |
| 30m, 17m, 12m, 10m | 10135 / 18100 / 24920 / 28090 kHz | prepared in the config, disabled |

Instead of a centre you can also give a range, e.g. `range_khz = [14080, 14100]`.

### Schedule: different bands by day and by night

Each band in `config.toml` has an `active` option:

* `"always"`: records all the time (the default, set for 20 m),
* `"day"`: daytime only (set for 15 m),
* `"night"`: night only (set for 80 and 40 m),
* a list of fixed UTC windows, e.g. `active = ["16:00-08:00"]` (may cross midnight) or `["06:00-09:00", "15:00-20:00"]`.

Day and night are computed from sunrise and sunset for the location in the `[schedule]`
section (the default is the centre of the Czech Republic, enter your own QTH). Each band can shift its window:

* `start_offset_minutes`: shifts the start (day: relative to sunrise, night: relative to sunset),
* `end_offset_minutes`: shifts the end (day: relative to sunset, night: relative to sunrise); a negative number means earlier.

Default schedule:

| Band | Records |
|---|---|
| 20 m | always |
| 15 m | from sunrise until 1 h after sunset |
| 80 m | from sunset to sunrise |
| 40 m | from sunset until 2 h after sunrise |

Print today's and tomorrow's schedule without starting a recording:

```
py rtty_rec.py --plan 2
```

For 9 December in the Czech Republic this gives: 80 m 14:58 – 06:44 UTC, 40 m 14:58 – 08:44 UTC, 15 m 06:44 – 15:58 UTC.
A band is switched on or off within a minute of the change; a band that switches on starts a new file,
which ends at the next full hour. The receivers in the Red Pitaya run all the time, the schedule only controls writing to disk.

## Why IQ and not audio

I recommend storing **IQ at 48 kS/s, 24 bit** (this is what the script does):

* One file contains the whole RTTY segment of the band (about 42 kHz usable), i.e. dozens of stations at once.
* Frequency, filter width, USB/LSB, AFC and even mistuning are chosen only at processing time; you can
  try the decoder repeatedly on the same signal with different tuning.
* 24 bit is the FPGA data as is, without rescaling, so weak signals and dynamic range are not lost.
* Audio for a particular station can be made at any time with `iq2audio.py`.

Audio (3 kHz) would be about 30× smaller, but it captures only one "tuned" station and can't be retuned.

### Disk space (uncompressed)

| Sample rate | 1 receiver / h | 6 receivers / h | 6 receivers / day |
|---|---|---|---|
| 48 kS/s | 1.04 GB | 6.2 GB | 149 GB (default 4-band schedule: about 69 GB in winter) |
| 96 kS/s | 2.1 GB | 12.4 GB | 299 GB |
| 192 kS/s | 4.1 GB | 24.9 GB | 597 GB |

`compress = "flac"` in the config compresses each file losslessly with the `flac` program
(must be installed) once its hour is closed. I estimate the saving on noisy IQ data at 20 to 40 %,
I have not measured it on real signals. Before each new segment the script checks free space
(`min_free_gb`) and stops if there is not enough.

96 kS/s is only useful when you want to cover a wider part of the band, e.g. 20 m during a contest (14080 – 14150).

## 1. Preparing the Red Pitaya

1. Download the SD card image from [red-pitaya-notes](https://pavel-demin.github.io/red-pitaya-notes/) (Getting started / Alpine section)
   and unzip it onto a microSD card (FAT32).
2. Optionally copy `apps/sdr_receiver_hpsdr/start.sh` to the root of the card, then the receiver starts by itself at power-on.
   Otherwise start it from the Red Pitaya web page (list of applications).
3. Connect the Red Pitaya by cable to the same network as the PC (Wi-Fi is not recommended, 6 receivers = about 2 MB/s of UDP).
4. Antenna to the RF input. Hardware recommendations:
   * input jumpers set to **LV (±1 V)**,
   * a **~30 MHz low-pass filter** in front of the input (the ADC runs at 125 MHz, without a filter FM broadcast and VHF alias into HF),
   * with a large antenna watch for overload from strong broadcast stations (the script logs `ADC overload`),
     with a small antenna or on 10/15 m a 10 – 20 dB preamplifier helps.

## 2. Installing on the PC (Windows)

1. Install Python 3.11 or newer from [python.org](https://www.python.org/downloads/windows/)
   (tick "Add python.exe to PATH" during installation).
2. In a command prompt: `py -m pip install numpy`
3. Put all files from the `SDR-recorder` folder into one folder, e.g. `C:\rtty-rec\`. Recordings are saved to
   `C:\rtty-rec\nahravky\` (a relative path in the config is taken from the folder containing `config.toml`),
   or set `dir` to another drive, e.g. `dir = "D:/recordings"` (forward slashes, or `\\`).
4. Connect the Red Pitaya by cable to the same network. Check that it can be found:

```
cd C:\rtty-rec
py rtty_rec.py --discover
```

   It prints the IP address; put it into `config.toml` as `host = "192.168.x.y"`.
   On Linux the steps are the same, just use `python3` instead of `py`.

**Firewall:** on the first start Windows may ask whether to allow Python; allow
"Private networks". If the recorder reports `Zadna data 3 s` (no data for 3 s), the firewall is the
most common cause: allow `python.exe` for incoming UDP, or check that the HPSDR application is running on the Red Pitaya.
No other HPSDR program (PowerSDR, Thetis…) may run at the same time, the Red Pitaya serves only one client.

**Power saving:** the PC must not go to sleep, otherwise recording stops. In Settings → System → Power
set sleep to "Never" (or `powercfg /change standby-timeout-ac 0`).

**FLAC (optional):** download `flac.exe` from [xiph.org](https://xiph.org/flac/download.html), put it into
`C:\rtty-rec\` or on the PATH and set `compress = "flac"` in the config.

## 3. Recording

```
py rtty_rec.py                    # runs until you stop it with Ctrl+C
py rtty_rec.py --duration 24h     # records for 24 hours and exits
start_rtty_rec.bat                # in a window, log to logs\rtty_rec.log, retries after an error
```

Result:

```
nahravky/2026-12-19/20m/20m_20261219_140000Z_14085kHz_RF.wav   (24-bit stereo, L = I, R = Q)
nahravky/2026-12-19/20m/20m_20261219_140000Z_14085kHz_RF.json  (centre, sample rate, start time)
```

* Segments are aligned to the full UTC hour (the first file is shorter, up to the next full hour).
* The WAV header is updated every 10 s, so the file stays readable even after a power cut.
* Lost UDP packets are replaced with zeros to keep the time axis right. The number of losses is in the log.
* Every minute the signal level in dBFS for each band and the number of ADC overloads are logged.
* If the Red Pitaya stops sending data (restart, network outage), the script restarts it after 3 s.
* The WAV also contains an `auxi` chunk with the centre frequency (SpectraVue/HDSDR format) and an
  HDSDR-style file name. HDSDR should therefore play the file with the correct scale, but I have not verified it.

### Permanent running on Windows (recommended)

Once, open PowerShell **as administrator** and run:

```
cd C:\rtty-rec
powershell -ExecutionPolicy Bypass -File .\install_task.ps1
```

The script creates a Task Scheduler task "RTTY nahravani" that:

* starts at PC boot and runs in the background **even when nobody is logged in**, so it is not affected by
  an AnyDesk disconnect, logging off or locking the screen,
* has no window, so it can't be stopped by an accidental click or by closing it,
* runs with `--forever`: if the Red Pitaya drops out or the network fails, the recorder retries every 30 s,
* prevents the PC from sleeping while it runs.

Status is in `C:\rtty-rec\logs\rtty_rec.log` and in the preview at http://127.0.0.1:8073/.
Control: `Stop-ScheduledTask "RTTY nahravani"`, `Start-ScheduledTask "RTTY nahravani"`,
uninstall with `Unregister-ScheduledTask "RTTY nahravani" -Confirm:$false`.
After changing `config.toml`, stop and start the task again.

Manual start in a window is `start_rtty_rec.bat`. Then: don't close the window, don't log off.
A click into the window no longer stops recording (the recorder turns QuickEdit mode off).

**Why recording used to stop:** QuickEdit is on in the Windows console window.
A single click into the window (e.g. over AnyDesk) is enough to pause the program until a key is pressed.
Other possible causes are the `--duration` parameter, lack of space (`min_free_gb`, shown in the log)
or the PC going to sleep. At the end of an AnyDesk session Windows may also log off or lock, depending on
the AnyDesk settings. The background task avoids all of this.

### Continuous running on Linux

Adjust the paths in `rtty-rec.service`, then:

```
sudo cp rtty-rec.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now rtty-rec
journalctl -u rtty-rec -f
```

## Band preview (antenna check)

The recorder has a built-in lightweight preview. While it runs, open
**http://127.0.0.1:8073/** in a browser to see the spectrum and waterfall of the selected band (switch at the top),
the level in dBFS, the number of ADC overloads and lost packets. The preview runs alongside recording,
nothing else needs installing and the Red Pitaya doesn't notice (data still go to a single client).

Antenna check only, without saving:

```
py rtty_rec.py --preview-only
```

How to tell the antenna is fine: with the antenna connected the noise in the spectrum rises visibly
(typically by 10 dB or more) and stations show in the waterfall. Without an antenna the noise line is flat and low.
`ADC overload` should stay at zero, otherwise attenuation is needed.

Port and access are set in `config.toml` in the `[preview]` section (`bind = "0.0.0.0"` makes
the preview reachable from a phone on the home network, `port = 0` turns it off).

![Preview with the simulator](nahled-ukazka.png)

## 4. Processing the recordings

### Playback in HDSDR

If HDSDR doesn't play the original 24-bit file completely, convert it:

```
py hdsdr_convert.py 20m_20261210_100000Z_14085kHz_RF.wav --length 120
```

This creates folders `hdsdr_s16`, `hdsdr_s24x` and `hdsdr_f32` with a file of the same name.
Without `--length` the whole file is converted, `--format s16` creates only one variant.
Open a file that is being recorded only after it is closed (on the full hour).

### Audio for a decoder

```
py iq2audio.py 20m_20261219_140000Z_14085kHz_RF.wav --mode lsb --dial 14085.71 -o station.wav
```

* `--dial` is the frequency a transceiver would show. With LSB and `dial = mark + 2.125 kHz` you get
  the standard 2125 / 2295 Hz tones without "reverse".
* `--rate` (default 12000), `--start` and `--length` (section in seconds), `--low` / `--high` (passband, default 200 – 3000 Hz).
* Volume is normalised automatically, set a fixed gain with `--gain-db`.
* Play the resulting WAV e.g. in fldigi via File → Audio → Playback.

To feed a decoder the full band width (multi-channel decoder, skimmer), read the IQ directly:

```python
import wave, numpy as np
w = wave.open("20m_..._RF.wav")
b = np.frombuffer(w.readframes(w.getnframes()), np.uint8).reshape(-1, 3).astype(np.int32)
v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
v = np.where(v >= 1 << 23, v - (1 << 24), v).reshape(-1, 2) / 2**23
iq = v[:, 0] + 1j * v[:, 1]     # 0 Hz = centre frequency from the file name
```

## Testing without hardware

```
start py fake_hermes.py --drop 0.002      # simulator with RTTY signals, drops 0.2 % of packets
# in config.toml: host = "127.0.0.1"
py rtty_rec.py --duration 3m
```

This is how the scripts were verified: 6 receivers at 48 kS/s, file splitting, filling in lost packets,
correct signal positions in the recording and conversion to audio (2125 / 2295 Hz tones).
They have not been tried with a real Red Pitaya or on Windows (tested on Linux), but the protocol is the
standard HPSDR Protocol 1 and the script uses nothing Linux-specific.

## Tip

**The OK DX RTTY Contest is on Saturday 19 December 2026, 00:00 – 23:59 UTC** (80, 40, 20, 15 and 10 m)
and is an ideal chance to record a lot of RTTY traffic at once. On 20 and 40 m during the contest
consider 96 kS/s or moving the centre, activity is often wider than ±24 kHz.
