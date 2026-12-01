# OpenHantek6022

[![Build](https://github.com/aabolfazl/OpenHantek/actions/workflows/build.yml/badge.svg)](https://github.com/aabolfazl/OpenHantek/actions/workflows/build.yml)
[![Latest release](https://img.shields.io/github/v/release/aabolfazl/OpenHantek?include_prereleases)](https://github.com/aabolfazl/OpenHantek/releases)

OpenHantek6022 is free software for **Hantek DSO-6022BE/BL** USB oscilloscopes and compatible devices.
It turns the scope into a desktop instrument with time, spectrum and XY views, automatic measurements,
cursors, a math channel and data export, and it can be driven by AI assistants through the
Model Context Protocol (MCP).

<p><img alt="OpenHantek6022 main window" width="100%" src="docs/images/screenshot_mainwindow.png"></p>

## Contents
* [Features](#features)
* [Supported devices](#supported-devices)
* [Install](#install)
* [Build from source](#build-from-source)
* [Usage](#usage)
* [AI assistants (MCP)](#ai-assistants-mcp)
* [Documentation](#documentation)
* [Contributing](#contributing)
* [Credits](#credits)
* [License](#license)

## Features

### Views
* Time, spectrum and XY views for every channel, switched from the view picker or with ⌘1 / ⌘2 / ⌘3 (Ctrl on Linux and Windows).
* An overview strip above the plot with a [zoom window](docs/images/screenshot_mainwindow_with_zoom.png): drag it to pan, drag its handles to zoom.
* Display interpolation *Off*, *Linear*, *Step* and *Sinc*.
* Digital phosphor to reveal short spikes, and a voltage histogram beside the time view.
* Light and [dark appearance](docs/images/screenshot_mainwindow_dark.png).

### Measurements and cursors
* 19 automatic measurements per channel - frequency, period, peak-peak, maximum, minimum, mean, RMS, AC RMS,
  cycle mean and RMS, amplitude, top, base, ±width, duty, rise and fall time, overshoot - over the whole screen
  or only between cursors A and B.
* Optional statistics (count, mean, minimum, maximum, standard deviation) over the acquisitions.
* Optional columns for the power dissipated in a load of 1..1000 Ω, the THD, and the musical note with its
  deviation in cent (A = 440 Hz), switched on in *Settings › Analysis*.
* Time cursors A/B and level cursors; the readout on the plot shows Δt, 1/Δt, ΔV and the value of each channel at both cursors.
* Spectrum levels in *dBV*, *dBu* or *dBm*, with adjustable span, scale, top level, window function and peak markers.
* A channel's name turns red when its input is clipped.

### Acquisition and trigger
* Time base 100 ns/div .. 10 s/div.
* Sample rates 100, 200, 500 S/s, 1, 2, 5, 10, 20, 50, 100, 200, 500 kS/s, 1, 2, 5, 10, 12, 15, 24, 30 MS/s
  (24 and 30 MS/s with CH1 only; 48 MS/s is not offered because USB streaming at that rate is unreliable).
* Hardware gain chosen from the vertical scale: 1x (±5 V for 1, 2 or 5 V/div), 2x (±2.5 V for 500 mV/div),
  5x (±1 V for 200 mV/div) and 10x (±500 mV for 20 or 50 mV/div).
* Downsampling up to 200x for better resolution and signal-to-noise ratio.
* Trigger modes *Auto*, *Normal* and *Single*, on CH1, CH2 or MATH, with a noise filter *Off*, *Low* or *High*;
  the header shows *Triggered* in green and *Waiting for trigger*, *Not triggered* or *Stopped* in red.
* Untriggered *Roll* mode for slow time bases of 200 ms/div .. 10 s/div.
* Probe attenuation 1..1000.
* Calibration output square wave from 32 Hz to 100 kHz, usable as a simple signal generator.
* Calibration values from the EEPROM or a model file; online offset calibration stores new values.

### Math channel
* Arithmetic: CH1+CH2, CH1-CH2, CH2-CH1, CH1×CH2.
* Analog: square, absolute value, sign, AC and DC part, linear-phase low-pass filter.
* Logic: and, or, xor, equality, comparison, and comparison with the trigger level.

### Export and workflow
* The plot as SVG, PNG, JPG or PDF, the whole window as an image, or a print-out; the data as CSV or JSON.
* One-key quick save to *Pictures › OpenHantek*.
* Every command is in the menu bar with its keyboard shortcut; *Help › Keyboard and Mouse* lists them with the plot gestures.
* All settings are saved and restored; settings files can be saved and opened.
* Translations for German, Spanish, French, Italian, Polish, Portuguese, Russian, Swedish and Chinese. Text added
  by the rebuilt interface is not translated yet - see [how to translate](openhantek/translations/Translation_HowTo.md).

## Supported devices
* **Hantek DSO-6022BE** and **DSO-6022BL**, and compatible scopes such as the **Voltcraft DSO-2020**.
* **SainSmart DDS120**, with a different analog front end and the sigrok-based firmware, which has some limitations.
* The code also has device models for the **Hantek DSO-6021**, **ISDS-205B** and **MDSO**.

OpenHantek6022 uploads free open-source firmware to the scope at start-up, so the original Hantek software and
firmware are not needed. A demo mode with simulated signals needs no device at all.

## Install
Pre-built packages are attached to each [release](https://github.com/aabolfazl/OpenHantek/releases):

| System | Package |
|---|---|
| Linux (Ubuntu 24.04 and newer) | `*_amd64.deb`, `*_arm64.deb`, `*.rpm`, `*.tar.gz` |
| macOS | `*.dmg`, one for Apple Silicon and one for Intel |
| Windows | `*_msvc_x64.zip` |

### Linux
Install the package with its dependencies, e.g. `sudo apt install ./openhantek_..._amd64.deb` or
`sudo dnf install ./openhantek-....rpm`. The packages install the udev rules for USB access; with the `.tar.gz`
copy `utils/udev_rules/60-openhantek.rules` to `/etc/udev/rules.d/` yourself and replug the scope.

### macOS
The app is signed ad hoc, not with an Apple Developer ID, so macOS may call a downloaded copy "damaged".
After copying it to *Applications* run once:

```bash
xattr -dr com.apple.quarantine /Applications/OpenHantek.app
```

### Windows
The original Hantek driver does not work; the scope needs the WinUSB driver. The release zip contains the signed
`driver/OpenHantek.inf`: right-click it and choose *Install*. The Device Manager then lists the scope under
*Universal Serial Bus devices*, e.g. *Hantek 6022BE - OpenHantek*. Alternatively assign WinUSB with
[Zadig](docs/build.md#microsoft-windows-usb-driver-install-with-zadig), as shown in this
[step-by-step guide](docs/OpenHantek6022_zadig_Win10.pdf).

## Build from source
Requirements:
* CMake 3.12 or newer
* Qt 6.2 or newer with the Widgets, PrintSupport, Svg and Network modules
* FFTW 3
* libusb 1.0.16 or newer
* A C++17 compiler (gcc, clang or MSVC)

```bash
git clone https://github.com/aabolfazl/OpenHantek.git
cd OpenHantek
mkdir build && cd build
cmake ..
make -j4
```

On Debian and Ubuntu, [`LinuxSetup_AsRoot`](LinuxSetup_AsRoot) installs the build requirements once and
[`LinuxBuild`](LinuxBuild) builds the program and its packages. Detailed instructions for
[Linux](docs/build.md#linux), [Raspberry Pi](docs/build.md#raspberrypi), [FreeBSD](docs/build.md#freebsd),
[macOS](docs/build.md#macos) and [Windows](docs/build.md#windows) are in [docs/build.md](docs/build.md).

Every push builds all of these packages on [GitHub Actions](https://github.com/aabolfazl/OpenHantek/actions/workflows/build.yml);
pushing a tag publishes them as a pre-release.

## Usage
* Start *OpenHantek (Digital Storage Oscilloscope)* from the application menu, or `OpenHantek` in a terminal.
  The start screen lists the connected scopes and loads their firmware; with exactly one ready scope it connects on its own.
* `OpenHantek --demoMode` runs the whole program on simulated signals. `OpenHantek --help` lists all options.
* A DSO-6022BL starts in oscilloscope mode only if its *H/P* button is pressed in before it is plugged in.
  Its logic analyser function is not supported; use [sigrok](https://sigrok.org) for that.

### Firmware
The scope keeps its firmware in RAM only, so it is uploaded after every power-up. If the scope was used with other
software (sigrok, the Hantek software or the old openhantek), unplug and replug it once so the right firmware is loaded.
The device menu in the header shows the firmware version, which must be FW0210.

### Offset calibration
The scope has a large zero-point error. To calibrate it:
1. Short-circuit both inputs, e.g. with a 50 Ω terminator or by connecting the probe tips to ground.
2. Choose *Oscilloscope › Calibrate Offset…*.
3. Set a slow time base of 10..100 ms/div, giving 100..10 kS/s.
4. Select every voltage scale of CH1 and CH2 one after the other.
5. Choose *Oscilloscope › Calibrate Offset…* again to finish.

The correction is stored in the EEPROM, or as an `*.ini` file, and applied from then on.

### AC coupling
A [small hardware modification](docs/HANTEK6022_AC_Modification.pdf) adds AC coupling, which OpenHantek6022 supports.
Another [modification](docs/HANTEK6022_Frequency_Generator_Modification.pdf) makes the calibration output jitter-free.

## AI assistants (MCP)
OpenHantek6022 can serve the [Model Context Protocol](https://modelcontextprotocol.io), so an assistant such as
Claude Code can read measurements, waveforms and spectra, change the setup, and switch the view, zoom or place the
cursors in your window to show you what it found. Turn it on in *Settings › MCP server* and copy the connection
command from the same page, or start the program with `--mcp <port>`. The server listens on `127.0.0.1` only, and
every request needs the application's access token. [docs/mcp.md](docs/mcp.md) lists the tools.

<p><img alt="MCP server settings" width="60%" src="docs/images/screenshot_mcp_settings.png"></p>

## Documentation
* [User manual](docs/OpenHantek6022_User_Manual.pdf) with technical specifications and schematics
* [Limitations](docs/limitations.md) of the hardware and how the software works around them
* [Developer information](docs/developer_info.md) and [adding a new device](docs/adddevice.md)
* [Building](docs/build.md) and [UI verification](docs/ui-verification.md)
* [MCP server](docs/mcp.md)

## Contributing
Issues and pull requests are welcome.
* Work on a branch other than *main* and write clear commit messages.
* Format the code with `clang-format -style=file -i` (or `make format`).
* Run the checks before sending changes: `workspace-tests` and `OpenHantek --demoMode --verify-workspace`
  ([details](docs/ui-verification.md)).

## Credits
OpenHantek was started by [David Gräff and others](https://github.com/OpenHantek/openhantek/graphs/contributors)
as [OpenHantek/openhantek](https://github.com/OpenHantek/openhantek). Martin Homuth-Rosemann continued it as
[OpenHantek/OpenHantek6022](https://github.com/OpenHantek/OpenHantek6022) and wrote the
[open-source firmware](https://github.com/Ho-Ro/Hantek6022API). This fork rebuilds the user interface and adds
the MCP server.

## License
OpenHantek6022 is free software under the GNU General Public License. The source files are licensed
GPL-2.0-or-later; the program as a whole is distributed under the [GNU GPL version 3](LICENSE).
