# Audiometer

**A dedicated stereo meter for your Mac, built around a Raspberry Pi Zero W.** Watch loudness history, inspect the spectrum and check stereo phase on a small touchscreen while your DAW stays full screen.

[中文安装指南](README.zh-CN.md) · [Serial protocol](docs/protocol.md) · [Display controls](docs/controls.md)

![Audiometer radar with stereo levels, loudness, phase correlation and a mid/side display](docs/radar.png)

| Spectrum | Vectorscope |
| --- | --- |
| ![31-band spectrum](docs/spectrum.png) | ![Stereo vectorscope](docs/scope.png) |

These screenshots come from the C++ renderer with simulated input. All text, meters and scales are drawn in code at 1024 × 600. This independent DIY project takes inspiration from TC Electronic's Clarity M. It has no affiliation with TC Electronic and includes no vendor firmware or artwork.

## How it works

The **Mac** taps stereo system playback through Core Audio, computes peak, RMS, correlation and FFT data with Swift and Accelerate, and runs FFmpeg's ebur128 filter for loudness and true peak. A menu bar app handles login startup, pause and USB reconnection.

The **Pi** receives 443-byte frames over a 3.3 V UART. It draws the radar, spectrum and vectorscope with C++17, SDL2 and FreeType. The DRM/KMS backend updates changed regions in a pair of scanout buffers. A USB touchscreen controls the meters and presets.

At 60 frames/s the link carries about 26.6 kB/s. A 48 kHz, 16-bit stereo PCM stream would need 192 kB/s. Sending measurements and short scope samples keeps the original single-core Pi Zero W usable. The target is 60 fps. Rendering speed depends on the screen, page and load.

## Try the display without hardware

On an Apple silicon Mac with Xcode Command Line Tools and Homebrew, run the following from the repository root.

```sh
brew install pkg-config sdl2 freetype
bash test.sh
open pi/ui0.png
```

This generates seven preview images, exercises the controls and checks incremental drawing against the two display buffers. It uses a synthetic frame and needs no access to system audio. On Linux the same test requires a C++17 compiler, pkg-config, SDL2, FreeType and DejaVu Sans. The test uses sips for PNG export when available.

## Hardware and wiring

- Apple silicon Mac running macOS 14.2 or later
- Raspberry Pi Zero W with Raspberry Pi OS Lite, SSH, a microSD card and its own power supply
- 1024 × 600 HDMI screen with USB touch, mini-HDMI cable and a USB OTG data connection to the Pi
- USB-to-TTL adapter with **3.3 V logic**, tested with an FT232RL

Power down both ends before wiring. Connect the adapter's USB port to the Mac. Use physical header numbers on the Pi.

| Adapter | Pi header | Purpose |
| --- | --- | --- |
| GND | Pin 6, GND | Common reference |
| TXD | Pin 10, GPIO15 / RXD | Meter data to the Pi |
| RXD | Pin 8, GPIO14 / TXD | Reset command to the Mac |
| VCC, DTR, CTS, RTS | Leave disconnected | Separate power, no flow control |

Never connect 5 V logic or an RS-232 level signal to the Pi GPIO. Use the Pi's USB data port for touch. HDMI carries the picture only.

## Install

### 1. Prepare the Pi

Use a dedicated Pi with a normal sudo-capable account. In `sudo raspi-config`, open the serial port settings. Disable the serial login shell and enable the UART hardware. Reboot and check `ls -l /dev/serial0`. The reference Zero W uses the PL011 UART on the GPIO header, exposed as `ttyAMA0`. Confirm the header mapping for your board. Check that the screen offers 1024 × 600 and that no desktop compositor owns the display.

### 2. Deploy from the Mac

Replace the example account and hostname with your own. Run these commands in the same shell.

```sh
git clone https://github.com/owen1820939655/audiometer.git
cd audiometer
export PI_HOST=pi@audiometer.local
bash Update.command
```

The script verifies the Pi files, transfers them over SSH, installs missing build dependencies, compiles on the Pi and runs a self-test. It installs and enables `audiometer-display.service` as the SSH user, with graphics, input and serial group access. On updates it backs up the previous binary and unit. It checks for a first frame and a stable process. It does not flash an SD card or change UART settings.

### 3. Build and launch the sender

```sh
brew install ffmpeg
bash mac/build.sh
open mac/build
```

Move `Audiometer.app` to your Applications folder and open it. The build is locally ad hoc signed. The app uses a Chinese menu and requests login startup on first launch. Open **选择 USB 串口 / Serial port**, select the adapter and quit and reopen the app to apply your choice. Allow system audio capture when macOS prompts you. The app remembers the selected port and retries when that device reconnects. Disable login startup with **登录时自动启动**.

Play audio on the Mac. The Pi should show a green status square and a sample rate. Tap the input label to compare receive and draw rates. The Mac processes playback locally without recording to disk. Each frame contains a short stereo sample excerpt for the scope, so use a trusted serial device.

## Check or roll back

Run these from the repository root with `PI_HOST` set.

| Command | What it does |
| --- | --- |
| `bash mac/build.sh test` | Checks 460 simulated frames through a pseudo-terminal, including reconnect, reset, pause and sleep/wake. Requires Python 3 and FFmpeg. |
| `bash Report.command` | Saves Pi startup, UART and render diagnostics locally. |
| `bash Screenshot.command` | Retrieves the last screenshot after you tap **Stereo** on the display. |
| `bash Restore.command` | Restores the binary and service saved before the last upgrade. Requires a previous installation. |

If the Mac shows no audio, check capture permission, the selected serial port and FFmpeg. If RX is zero, check crossed TX/RX, common ground, UART mapping and the disabled serial console. If the image works but touch does not, check the USB data path and run `lsusb` on the Pi.

## Measurement limits

Stereo only. Channel bars show sample peaks. The true-peak descriptor shows a running maximum. Spectrum columns summarize FFT bins. Mono deviation is an energy estimate, and the sliding ten-second value is the maximum short-term reading in that window. Treat these as mixing aids. This project has not been validated for broadcast compliance.

The public sources are based on the Mac 3.1 sender and Pi 6.1 renderer, with a device picker and a general-purpose installer. See [mac](mac/) and [pi](pi/) for the two programs. FFmpeg and the system libraries are installed separately.
