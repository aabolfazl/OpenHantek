# OpenHantek6022
[![GitHub CI](https://github.com/OpenHantek/OpenHantek6022/actions/workflows/build.yml/badge.svg)](https://github.com/OpenHantek/OpenHantek6022/actions/workflows/build.yml)
[![Stability: Active](https://masterminds.github.io/stability/active.svg)](https://masterminds.github.io/stability/active.html)
[![Downloads total](https://img.shields.io/github/downloads/OpenHantek/OpenHantek6022/total?color=blue)](https://github.com/OpenHantek/OpenHantek6022/releases)

[![GitHub release (latest by date)](https://img.shields.io/github/v/release/OpenHantek/OpenHantek6022)](https://github.com/OpenHantek/OpenHantek6022/releases/latest)
[![GitHub Release Date](https://img.shields.io/github/release-date/OpenHantek/OpenHantek6022?color=blue)](https://github.com/OpenHantek/OpenHantek6022/releases/latest)
[![Downloads of latest release](https://img.shields.io/github/downloads/OpenHantek/OpenHantek6022/latest/total?color=blue)](https://github.com/OpenHantek/OpenHantek6022/releases/latest)

[![GitHub commits since latest release](https://img.shields.io/github/commits-since/OpenHantek/OpenHantek6022/latest?color=lightblue)](https://github.com/OpenHantek/OpenHantek6022/commits/main)
[![Downloads of latest devdrop](https://img.shields.io/github/downloads/OpenHantek/OpenHantek6022/devdrop/total?color=lightblue)](https://github.com/OpenHantek/OpenHantek6022/releases/tag/devdrop)


OpenHantek6022 is a free software for **Hantek DSO6022** USB digital signal oscilloscopes that is actively developed on
[github.com/OpenHantek/OpenHantek6022](https://github.com/OpenHantek/OpenHantek6022) - but only for Hantek 6022BE/BL and compatible scopes (Voltcraft, Darkwire, Protek, Acetech, etc.).

**This project gives no support for its [currently unmaintained](https://github.com/OpenHantek/openhantek/issues/277) predecessor [openhantek](https://github.com/OpenHantek/openhantek).**

<p><img alt="OpenHantek6022 main window" width="100%" src="docs/images/screenshot_mainwindow.png"></p>

#### Content
* [About OpenHantek6022](#about-openhantek6022)
* [Features](#features)
* [AC Coupling](#ac-coupling)
* [Continuous Integration](#continuous-integration)
* [Building OpenHantek6022 from source](#building-openhantek6022-from-source)
* [Install Prebuilt Binary Packages](#install-prebuilt-binary-packages)
* [Run OpenHantek6022](#run-openhantek6022)
  + [Offset Calibration](#offset-calibration)
  + [AI Assistants (MCP)](#ai-assistants-mcp)
  + [USB Access](#usb-access)
* [Important!](#important)
* [Specifications, Features, Limitations and Developer Documentation](#specifications-features-limitations-and-developer-documentation)
* [Contribute](#contribute)
* [Other DSO Open Source Software](#other-dso-open-source-software)
* [Other Related Software](#other-related-software)
* [History](#history)
* [Donate](#please-help-the-victims-of-the-war)
<!-- * [Donate for FSF](#donate-for-fsf) -->

## About OpenHantek6022
* OH6022 works with digital USB 2 channel scopes that are based on the Cypress EzUSB processor,
these devices are typically announced as scopes with a max. sample rate of 48 MS/s
(even if this theoretical rate works not reliable on most systems due to USB protocol overhead).  
Supported devices:
  - **Hantek 6022BE** and **6022BL** as well as compatible scopes (e.g. **Voltcraft DSO-2020**).
  - **SainSmart DDS120** (thx [msiegert](https://github.com/msiegert)) - this device has a different
  analog front end and uses the
  [slightly improved sigrok firmware](https://github.com/Ho-Ro/sigrok-firmware-fx2lafw),
  which has [some limitations](https://sigrok.org/wiki/SainSmart_DDS120/Info#Open-source_firmware_details)
  compared to the Hantek scopes (see [#69](https://github.com/OpenHantek/OpenHantek6022/issues/69#issuecomment-607341694)).
* Demo mode is provided by the `-d` or `--demoMode` command line option.
* Fully supported operating system: Linux; developed under debian stable (currently *trixie*) for amd64 architecture.
* Raspberry Pi packages (raspbian stable)
* Compiles under FreeBSD (packaging / installation: work in progress, thx [tspspi](https://github.com/tspspi)).
* Other operating systems builds: [Windows](docs/images/screenshot_mainwindow_win.png) (mostly untested) & macOS (completely untested).
  **No support for non-Linux related issues unless a volunteer steps in!**
* Uses [free open source firmware](https://github.com/Ho-Ro/Hantek6022API), no longer dependent on nonfree Hantek firmware.
* Extensive [User Manual](docs/OpenHantek6022_User_Manual.pdf) with technical specs and schematics.

## Features
* Time, spectrum and XY views for all device supported channels, switched from the view picker or with ⌘1/⌘2/⌘3 (Ctrl on Linux and Windows).
* A channel's name turns red when its input is clipped.
* Settable probe attenuation factor 1..1000 to accommodate a variety of different probes.
* 19 automatic measurements per channel - frequency, period, peak-peak, max/min, mean, RMS, AC RMS, cycle mean and RMS,
  amplitude, top/base, ±width, duty, rise/fall time, overshoot - over the whole screen or only between cursors A and B,
  with optional statistics (count, mean, min, max, standard deviation) over the acquisitions.
* Spectrum levels as *dBV* (0 dBV = 1 V rms), *dBu* (0 dBu = 1 mW @ 600 Ω) or *dBm* (0 dBu = 1 mW @ 50 Ω), selectable in Settings › Analysis;
  span, scale, top level, window function and peak markers in the setup panel.
* Optional extra columns in the measurement table, switched on in Settings › Analysis: the power dissipated in a load of 1..1000 Ω,
  the THD of the signal, and the musical note with its deviation in cent (*twelve equal*, A = 440 Hz) - useful to tune e.g. a guitar.
* Math channel arithmetical modes for CH1 and CH2:  
  CH1+CH2, CH1-CH2, CH2-CH1, CH1*CH2
* Math channel analog modes for CH1 or CH2:  
  Square, abs, sign, AC and DC part, linear phase low pass filtering
* Math channel logical modes for CH1 and CH2:  
  And, or, xor, equality, comparison
* Math channel logical modes for CH1 or CH2:  
  Compare with trigger level
* Time base 10 ns/div .. 10 s/div.
* Sample rates 100, 200, 500 S/s, 1, 2, 5, 10, 20, 50, 100, 200, 500 kS/s, 1, 2, 5, 10, 12, 15, 24, 30 MS/s (24 & 30 MS/s in CH1-only mode, 48 MS/s not supported due to unstable USB data streaming).
* Hardware input gain automatically selected based on vertical sensitivity: 1x (up to ±5 V for 1, 2 or 5 V/div), 2x (up to ±2.5 V for 500 mV/div), 5x (up to ±1 V for 200 mV/div) and 10x (up to ±500 mV for 20 or 50 mV/div).
* Downsampling (up to 200x) increases resolution and SNR.
* Calibration output square wave signal frequency can be selected between 32 Hz .. 100 kHz in small steps (*poor person's* signal generator).
A [little HW modification](docs/HANTEK6022_Frequency_Generator_Modification.pdf) provides a jitter free HW-driven calibration output signal instead of the interrupt driven SW-output.
* Trigger source: *CH1*, *CH2*, *MATH*, set from the trigger control in the bottom dock.
* Trigger modes: *Normal*, *Auto* and *Single*; the header shows *Triggered* in green, and *Waiting for trigger*,
  *Not triggered* or *Stopped* in red.
* Untriggered *Roll* mode can be selected for slow time bases of 200 ms/div .. 10 s/div.
* Trigger noise filter *Off* (trigger also on glitches), *Low* and *High* (for noisy signals).
* Display interpolation modes *Off*, *Linear*, *Step* and *Sinc*.
* Calibration values loaded from eeprom or a model configuration file.
* Online offset calibration creates a configuration file for persistent data storage.
* [Calibration program](https://github.com/Ho-Ro/Hantek6022API/blob/main/README.md#create-calibration-values-for-openhantek) to create these values automatically.
* Digital phosphor effect to notice even short spikes; simple eye-diagram display with alternating trigger slope.
* Histogram function for voltage channels on right screen margin.
* An overview strip above the plot with a [zoom window](docs/images/screenshot_mainwindow_with_zoom.png): drag it to pan, drag its handles to zoom.
* Time cursors A/B and level cursors; the readout on the plot shows Δt, 1/Δt and ΔV, and values at both cursors per channel.
* Export of the plot as SVG, PNG, JPG or PDF, of the whole window as an image, or to the printer; data export as CSV or JSON;
  one-key quick save to *Pictures › OpenHantek*.
* Light and [dark appearance](docs/images/screenshot_mainwindow_dark.png).
* Every command is in the menu bar with its keyboard shortcut; *Help › Keyboard and Mouse* lists the shortcuts and plot gestures.
* An optional [MCP server](docs/mcp.md) lets AI assistants such as Claude Code read measurements and waveforms and drive the scope.
* All settings will be saved to a configuration file and loaded again.
* French, German, Italien, Russian and Spanish localisation complete; Chinese, Polish and Swedish is updated regularily; Portuguese translation ongoing - [volunteers welcome](openhantek/translations/Translation_HowTo.md)!

## AC Coupling
A [little HW modification](docs/HANTEK6022_AC_Modification.pdf) adds AC coupling. OpenHantek6022 supports this feature since v2.17-rc5 / FW0204.

## Continuous Integration
Every commit triggers a workflow on
[GitHub Actions](https://github.com/OpenHantek/OpenHantek6022/actions/workflows/build.yml)
that builds and packages OpenHantek6022 for:

* Linux (`*_amd64.deb`, `*_arm64.deb`, `*.rpm`, `*.tar.gz`)
* Windows (<!--`*_mingw_x64.zip`, -->`*_msvc_x64.zip`)
* macOS - (`*_osx_arm64.dmg`, `*_osx_x86_64.dmg`, `*.tar.gz`)

[![GitHub CI](https://github.com/OpenHantek/OpenHantek6022/actions/workflows/build.yml/badge.svg)](https://github.com/OpenHantek/OpenHantek6022/actions/workflows/build.yml)
This status badge here (and on top) show the build status.

## Building OpenHantek6022 from source
The preferred way to run OpenHantek6022 is to build it from source on your system, especially under Linux.

The easiest way to get an up-to-date working code base is to clone the code from here via

````git clone https://github.com/OpenHantek/OpenHantek6022.git````

and then build it locally, for this you will need the following software:

* [CMake 3.12+](https://cmake.org/download/)
* [Qt 6.2+](https://www1.qt.io/download-open-source/) with the Widgets, PrintSupport, Svg and Network modules
* [FFTW 3+](http://www.fftw.org/) (prebuild files will be downloaded on windows)
* [libusb-1.0](https://libusb.info/), version >= 1.0.16 (prebuild files will be used on windows)
* A compiler that supports C++11 - tested with gcc, clang and msvc

We have build instructions available for [Linux](docs/build.md#linux), [Raspberry Pi](docs/build.md#raspberrypi), [FreeBSD](docs/build.md#freebsd), [Apple macOS](docs/build.md#macos) and [Microsoft Windows](docs/build.md#windows).  
For RPi4 see also [issue #28](https://github.com/OpenHantek/OpenHantek6022/issues/28).

To make building for Linux even easier, I provide two shell scripts:

* [`LinuxSetup_AsRoot`](LinuxSetup_AsRoot), which installs all build requirements. You only need to call this script once (as root) if you have cloned the project.
* [`LinuxBuild`](LinuxBuild) configures the build, builds the binary and finally creates the packages (deb, rpm and tgz) that can be installed as described in the next paragraph.

If you make small changes to the local source code, it is sufficient to call `make -j4` or `fakeroot make -j4 package` in the `build` directory.

## Install Prebuilt Binary Packages
* [![Downloads of latest release](https://img.shields.io/github/downloads/OpenHantek/OpenHantek6022/latest/total?color=blue)](https://github.com/OpenHantek/OpenHantek6022/releases/latest)
Download Linux (Ubuntu 2404 LTS), macOS (13) and Windows (MSVC2022) packages for your convenience from the [Releases](https://github.com/OpenHantek/OpenHantek6022/releases) page.
* [![Downloads of latest devdrop](https://img.shields.io/github/downloads/OpenHantek/OpenHantek6022/devdrop/total?color=lightblue)](https://github.com/OpenHantek/OpenHantek6022/releases/tag/devdrop)
If you want to follow ongoing development, packages built from a fairly recent commit are available in the rolling
[devdrop release](https://github.com/OpenHantek/OpenHantek6022/releases/tag/devdrop).
Individual features or elements of the GUI may still change.
* These binary packages are built on stable operating system versions and require an up-to-date system.
* As I develop on a *Debian stable* system my preferred (native) package format is `*.deb`.
The program itself and the `*_amd64.deb` package built on my local system is tested for completeness and correctness.
The precompiled packages are only randomly tested - if at all - and the installation of the `*.rpm` packages is untested.
* To install the downloaded `*.deb` package, open a terminal window, go to the package directory and enter the command (as root) `apt install ./openhantek_..._amd64.deb`.
This command will automatically install all dependencies of the program as well.
* For installation of `*.rpm` packages follow similar rules, e.g. `dnf install ./openhantek-...-1.x86_64.rpm`.
* The `*.tar.gz` achives contain the same files as the `*.deb` and `*.rpm` packages for quick testing.  
Do not use for a permanent installation.  
Do not report any issues about the `*.tar.gz`!
* Get macOS packages from [macports](https://www.macports.org/ports.php?by=name&substr=openhantek) - thx [ra1nb0w](https://github.com/ra1nb0w).
* The macOS app is signed ad hoc, not with an Apple Developer ID, so macOS may call a downloaded copy "damaged".
  After copying it to *Applications* run `xattr -dr com.apple.quarantine /Applications/OpenHantek.app` once
  ([#450](https://github.com/OpenHantek/OpenHantek6022/issues/450)).
* Get [Fedora rpm packages](https://pkgs.org/download/openhantek) - thx [Vascom](https://github.com/Vascom).
* Download [(untested) builds from last commit(s)](https://github.com/OpenHantek/OpenHantek6022/actions/workflows/build.yml). Select the preferred `workflow run` and go to `Artifacts`.

## Run OpenHantek6022
On a Linux system start the program via the menu entry *OpenHantek (Digital Storage Oscilloscope)* or from a terminal window as `OpenHantek`.

You can explore the look and feel of OpenHantek6022 without the need for real scope hardware by running it from the command line as: `OpenHantek --demoMode`.

Note: To use the 6022BL in scope mode, make sure the "H/P" button is pressed before plugging in.

### Using Hantek 6022BL LA Function
The [Hantek6022BL](https://sigrok.org/wiki/Hantek_6022BL) can either be used as oscilloscope or as logic analyzer,
but not both at the same time - it is not a mixed-signal-oscilloscope (MSO).
If you want to use the LA part, then [sigrok](https://sigrok.org) is the way to go, it works (besides Linux) also for MacOS and Windows.
There is no point in supporting the LA input from OpenHantek.

### Offset Calibration
The oscilloscope has quite a large zero point error. To calibrate the offset quickly, simply proceed as follows:
1. Short-circuit both inputs, e.g. with a 50Ω terminating plug or by short-circuiting the probe inputs.
2. Activate the menu setting Oscilloscope/Calibrate Offset.
3. Set a slow timebase of 10..100 ms/div, resulting sample rate is 100..10 kS/s.
4. Slowly select all voltage settings for CH1 and CH2 one after the other.
5. Finally deactivate the menu setting Oscilloscope/Calibrate offset.

The offset correction is now active and is also permanently saved in EEPROM or as an `*.ini` file when switched off.

### AI Assistants (MCP)
OpenHantek6022 can serve the [Model Context Protocol](https://modelcontextprotocol.io), so an assistant such as
Claude Code can read measurements, waveforms and spectra, change the setup, and switch the view, zoom or place the
cursors in your window to show you what it found. Turn it on in *Settings › MCP server* and copy the connection
command from the same page, or start the program with `--mcp <port>`. The server only listens on `127.0.0.1` and
every request needs the application's access token. See [docs/mcp.md](docs/mcp.md) for the tools it offers.

<p><img alt="MCP server settings" width="60%" src="docs/images/screenshot_mcp_settings.png"></p>

The plot is drawn with Qt's QPainter, so OpenGL is no longer required; the former `-e` / `--useGLES` option is gone.

### USB Access
USB access for the device is required (unless using demo mode):
* Starting with version 3.4.1 the program detects USB disconnections and tries to reconnect instead of terminating with an error.
* **_Linux/Unix_**  
You need to copy the file `utils/udev_rules/60-openhantek.rules` to `/etc/udev/rules.d/` or `/usr/lib/udev/rules.d/` and replug your device.
Note: If OpenHantek is installed from a `*.deb` or `*.rpm` package this file is installed automatically into `/usr/lib/udev/rules.d/`.
* **_Windows_**  
__Caution: The original Hantek driver for Windows doesn't work!__  
__You have to assign the correct WinUSB driver:__

  - The signed `.inf` file `OpenHantek.inf` for all devices - [provided by VictorEEV](https://www.eevblog.com/forum/testgear/hantek-6022be-20mhz-usb-dso/msg4418107/#msg4418107)
  and [updated](https://github.com/OpenHantek/OpenHantek6022/pull/323) by [gitguest0](https://github.com/gitguest0) - 
  is available in the `openhantek_xxx_win_x64.zip` [binary distribution](https://github.com/OpenHantek/OpenHantek6022/releases) in directory `driver`.

  - Right-click on `OpenHantek.inf` and select "install" from the pull-down menu.

  - The Device Manager will show (under "Universal Serial Bus devices") the name and state according to the firmware loaded (e.g. `Hantek 6022BE - Loader`, `Hantek 6022BE - OpenHantek`).
  The [PulseView/sigrok-cli](https://sigrok.org/) firmware is also recognized (e.g. `Hantek 6022BE - Sigrok`).

  It is recommended to use the `.inf` file, but it is also possible to alternatively use the [**Zadig**](docs/build.md#microsoft-windows-usb-driver-install-with-zadig) tool
  and follow the good [step-by-step tutorial](docs/OpenHantek6022_zadig_Win10.pdf) provided by [DaPa](https://github.com/DaPa).

## Important!
The scope doesn't store the firmware permanently in flash or eeprom, it must be uploaded after each power-up and is kept in ram 'til power-down.
If the scope was used with a different software (old openhantek, sigrok or the windows software) the scope must be unplugged and replugged one-time before using it with OpenHantek6022 to enable the automatic loading of the correct firmware.
The top line of the program must display the correct firmware version (FW0210).

## Specifications, Features, Limitations and Developer Documentation
I use this project mainly to explore how DSP software can improve and extend the [limitations](docs/limitations.md)
of this kind of low level hardware. It would have been easy to spend a few bucks more to buy a powerful scope - but it would be much less fun :)
Please refer also to the [developer info](docs/developer_info.md).

## Contribute
We welcome any reported GitHub issue if you have a problem with this software. Send us a pull request for enhancements and fixes. Some random notes:
   - Read [how to properly contribute to open source projects on GitHub][10].
   - Create a separate branch other than *main* for your changes. It is not possible to directly commit to main on this repository.
   - Write [good commit messages][11].
   - Use the same [coding style and spacing][13] -> install clang-format and use make target: `make format` or execute directly: `clang-format -style=file -i *.cpp *.h`.
   - It is mandatory that your commits are [Signed-off-by:][12], e.g. use git's command line option `-s` to append it automatically to your commit message:
     `git commit -s -m 'This is my good	commit message'`
   - Open a [pull request][14] with a clear title and description.
   - Read [Add a new device](docs/adddevice.md) if you want to know how to add a device.
   - We recommend QtCreator as IDE on all platforms. It comes with CMake support, a decent compiler, and Qt out of the box.

[10]: http://gun.io/blog/how-to-github-fork-branch-and-pull-request
[11]: http://tbaggery.com/2008/04/19/a-note-about-git-commit-messages.html
[12]: https://github.com/probot/dco/blob/master/README.md
[13]: http://llvm.org/docs/CodingStandards.html
[14]: https://help.github.com/articles/using-pull-requests

## Other DSO Open Source Software
* [Firmware used by OpenHantek and python bindings for 6022BE/BL](https://github.com/Ho-Ro/Hantek6022API)
* [sigrok](http://www.sigrok.org)

## Other Related Software
* [HScope for Android](https://www.martinloren.com/hscope/) A one-channel basic version is available free of charge (with in-app purchases).

## History
The program was initially developed by [David Gräff and others](https://github.com/OpenHantek/openhantek/graphs/contributors)
on [github.com/OpenHantek/openhantek](https://github.com/OpenHantek/openhantek),
but David [stopped maintaining](https://github.com/OpenHantek/openhantek/issues/277) the programm in December 2018 and I took over. 

<!--
## Donate for FSF
If you really enjoy this project and would like to donate, please give it to the [Free Software Foundation](https://www.fsf.org/).
Without the FSF, we wouldn't have this [free software](https://www.gnu.org/philosophy/free-sw.html) that we can use today.
-->

# Please Help the Victims of the War!
**Openhantek6022** is a project where people from all over the world collaborate peacefully, regardless of where they live.
If you are lucky enough to live in peace, please [**donate**](https://www.icrc.org/en/donate/ukraine) 
to the *International Committee of the Red Cross*.

![blue-yellow](docs/images/blue-yellow.png)

