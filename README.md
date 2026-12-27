# Dualito - ASIO® Dual Audio Devices

<img src="docs/images/dualito-icon.png" alt="Dualito icon" width="96"> <img src="docs/images/asio-compatible-logo.png" alt="ASIO compatible. ASIO is a registered trademark of Steinberg Media Technologies GmbH" width="102">

**English** · [Español](README.es.md)

**Use two audio interfaces at the same time in one Windows DAW.** Dualito is a free, open-source
64-bit ASIO driver that joins two ASIO audio interfaces, even from different brands, into a single
device. Record through one and listen through the other, or use the inputs and outputs of both.

**[Download the installer](https://github.com/80Legacy/dualito-asio-dual-audio-devices/releases/latest)** (Windows 10 or 11, 64-bit)

![Dualito settings window in English: two audio interfaces, their inputs and outputs, main clock and safety margin](docs/images/dualito-en.png)

## What it does

- Joins two ASIO interfaces into one device, so your DAW sees the channels of both.
- Keeps both devices in sync with continuous clock drift correction. The main device's audio is
  passed through untouched; only the other one is resampled.
- Reports its latency, so the DAW can place recordings. What the interfaces themselves leave out can be
  [measured with a cable](#recordings-a-few-milliseconds-late) and added.
- Keeps working if a device is unplugged, and asks the DAW to reload it when it returns. With both off, the
  DAW stays open in silence.
- Keeps an icon next to the Windows clock, for quick changes with or without the DAW open.
- Works in English and Spanish. It does not modify your DAW.

## Install and use

1. Close your DAW and run `Dualito-Setup.exe`. The installer is not code-signed yet, so Windows
   SmartScreen may warn you. You can also [build it yourself](#build).
2. Open **Dualito** from the Start menu. Choose the two devices and which one records and which one
   plays.
3. In your DAW's audio settings, choose the ASIO device **Dualito - Dual Audio Devices**.
4. Turn your monitors down for the first test.

### The icon next to the clock

Dualito's icon is in the Windows notification area, next to the clock, whether your DAW is open or
not. Click it to open the settings, right-click it to go straight to the settings of either device, or
point at it while the DAW is using Dualito to see the latency. It starts with Windows; its menu lets
you turn that off or close it.

![Menu of the Dualito tray icon, with the settings of Dualito and of each audio interface](docs/images/dualito-tray-en.png)

Windows hides new icons at first. To keep it in sight, click the **^** arrow and drag Dualito onto the
taskbar, or turn on **Dualito - Dual Audio Devices** in Windows Settings > Personalization > Taskbar >
Other system tray icons. If there is no **^** arrow, that list is the only way.

To uninstall Dualito, use Windows Settings > Apps. Dualito is independent from your DAW's installation.

## What has been tested

| Status | What |
|---|---|
| Tested | Windows 11, Neural DSP Quad Cortex + Neve 1073 SPX-D at 48 kHz, blocks of 64, 128 and 512, with no dropouts in runs of up to 7 minutes |
| Tested | Fender Studio Pro 8.2 opens both devices and runs without dropouts |
| Tested | Unplugging, busy devices and sample rate changes, with simulated devices |
| **Not confirmed yet** | A complete recording checked by ear |
| **Not tested** | Any other interface (Focusrite, Allen & Heath SQ, etc.) and any other DAW (REAPER, Cubase, Ableton Live, FL Studio, etc.) |

With a block of 128 at 48 kHz, reported latency was about 5 ms in and 9 ms out: 14.3 ms in total. The
real round trip, measured with a cable from the Neve to the Quad Cortex, was 17.8 ms. In a 10-minute
run it stayed within 0.1 ms after the first minute; right after opening the devices it can move by up
to 0.9 ms. With the measured difference saved, a take in Studio Pro landed 0.1 ms from its place instead
of 3.6 ms late. No driver has zero latency.

**Tried it with other hardware?** [Tell us how it went](https://github.com/80Legacy/dualito-asio-dual-audio-devices/issues/new/choose).
Reports and improvements are welcome: see [CONTRIBUTING](CONTRIBUTING.md).

## Frequently asked questions

**Can I use two audio interfaces at once on Windows?**
Yes. Most DAWs open only one ASIO driver at a time. Dualito is that one driver, and it opens your
two interfaces behind it.

**Is this like an Aggregate Device on a Mac?**
It is the same idea for ASIO on Windows, limited to two devices.

**Can I use one interface for input and another for output?**
Yes, that is the main use. For example, record from a Quad Cortex and listen through a Neve.

**How is it different from ASIO4ALL or FlexASIO?**
Those reach the hardware through Windows audio. Dualito uses each interface's own ASIO driver.

**Do both devices need the same sample rate?**
No. If they differ, the second one is converted. Using the same rate is still best.

**Can I use the same model twice?**
Only if its manufacturer installs a separate ASIO driver for each unit. Most do not.

## Recordings a few milliseconds late

Dualito adds up the latency each manufacturer's driver reports, plus its own. If a device does not
report all of its delay, recordings land late by the difference: 3.6 ms on the pair we measured. To
correct it, build the tools, close the DAW, mute your monitors, run a cable from the playback
device's output to analog input 1 or 2 of the recording device, and run:

`loopback_test DualAudioDevices.dll 128 120 -20 1 result.csv save`

It plays quiet sweeps, shows the real and reported round trip and saves the difference for that pair
of devices, sample rate and block size (here 128). Repeat it for each block size you use. It works
when one device records and the other plays.

## How it works

Each interface has its own clock, and two clocks never run at exactly the same speed. The **main**
device, by default the one that records, sets the pace. A lock-free buffer, a windowed-sinc
resampler and a slow control loop follow the difference for the other device. The driver measures
how regular each device is, so latency can change slightly between sessions.

Settings and log: `%APPDATA%\Dual Audio Devices`.

## Build

Requires Visual Studio with C++. `./build.ps1` builds into `build\`. The installer is built with
[Inno Setup](https://jrsoftware.org/isinfo.php): `ISCC.exe installer\setup.iss`.

| Program | Purpose |
|---|---|
| `bridge_test` | Drift, audio purity and formats, in simulated time |
| `system_test DLL [n]` | The whole DLL with two simulated devices; compares real and reported latency |
| `live_test` | Real devices, with silent outputs |
| `loopback_test` | Real round trip through a cable, compared with the reported latency |
| `probe` | What each installed ASIO driver reports |

## License

[GPL-3.0](LICENSE). It includes Steinberg ASIO SDK headers under their GPLv3 option
([license](third_party/asio/LICENSE.txt)). The ASIO logo is Steinberg's and is not covered by the GPL.

ASIO is a registered trademark of Steinberg Media Technologies GmbH. Dualito is an independent
project, not affiliated with Steinberg, Fender, Neural DSP, AMS Neve or any other brand mentioned.
