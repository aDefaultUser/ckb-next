# ckb-next: Corsair RGB Driver for Linux

[![Linux](https://img.shields.io/badge/platform-Linux-informational?logo=linux&logoColor=white)](#build-and-install)
[![Qt](https://img.shields.io/badge/Qt-6%20%7C%205.12%2B-41cd52?logo=qt&logoColor=white)](#build-and-install)
[![License: GPL v2](https://img.shields.io/badge/license-GPLv2-blue.svg)](LICENSE)
[![CMake](https://img.shields.io/badge/build-CMake-064f8c?logo=cmake&logoColor=white)](#build-and-install)

**ckb-next** is an open-source driver for Corsair keyboards, mice, mousepads and headset stands. It brings much of the functionality of Corsair's proprietary iCUE software to Linux, including per-key RGB animations, macros, key bindings and DPI control.

This repository ([aDefaultUser/ckb-next](https://github.com/aDefaultUser/ckb-next)) is an actively revived fork of the upstream [ckb-next/ckb-next](https://github.com/ckb-next/ckb-next) project. It builds on all of upstream's work and adds support for newer hardware, magnetic switch features and a refreshed interface. All credit for the original driver goes to the upstream ckb-next developers and the original ckb author, [ccMSC](https://github.com/ccMSC/).

> __DISCLAIMER__: ckb-next is not an official Corsair product. It is licensed under the GNU General Public License (version 2) in the hope that it will be useful, but with NO WARRANTY of any kind.

## What's new in this fork

- **Corsair K70 PRO RGB TKL** magnetic mechanical keyboard (`1b1c:2b14`)
  - 256-byte Bragi transport and the alternate RGB lighting resource for full per-key RGB
  - Game Mode key, media keys, the rotary dial (volume up/down, press to mute) and the Fn shortcuts printed on F1 to F8
- **Polling rate control up to 8000 Hz** (0.125 ms) on devices that support it
- **Magnetic switch tuning** on the K70 PRO RGB TKL, in a dedicated per-key **Actuation** tab
  - Interactive keyboard map, color coded by actuation depth and Rapid Trigger mode, with quick selection of all magnetic keys, WASD or the gaming cluster
  - Actuation point from 0.1 mm to 4.0 mm and Rapid Trigger (Off, Standard or Continuous) with 0.1 mm to 1.0 mm press and release sensitivity, set per key with sliders or one-click presets
  - Switch travel visualizer showing the configured actuation point and Rapid Trigger window for the selected keys
  - Settings are saved per key in each mode and sent to the daemon FIFO as grouped per-key `actuation` and `rapidtrigger` commands. They live in the keyboard's volatile resources, so the daemon re-sends them whenever the device enters software mode.
- **iCUE-inspired dark interface** with a backlit keyboard preview: dark brushed deck, rounded keycaps, per-key RGB underglow and illuminated legends. Prefer your desktop's look? Pick **System Native** under *Settings > Application > Theme* (takes effect after a restart).

## AI-assisted development

Large language models (LLMs) were used throughout the development of this fork, including the K70 PRO RGB TKL device support, the magnetic switch protocol work, the GUI overhaul and this documentation. The additions in this fork have seen far less real-world use than upstream ckb-next, so please treat them with some caution.

Hardware testing and bug reports are very welcome, especially from owners of the K70 PRO RGB TKL and other recent Bragi devices. When opening an issue, please include your device, keyboard layout, firmware version and the daemon log.

## Key capabilities

Built on top of upstream ckb-next's existing feature set:

- The full upstream device lineup: keyboards, mice, mousepads and headset stands
- Independent control of multiple devices
- Per-key lighting, animations and reactive lighting
- Customizable key bindings and macros
- Multiple profiles and modes, with saving to hardware on supported devices
- Adjustable mouse DPI, including DPI changes on button press
- United States, European and many other keyboard layouts

See the upstream [Supported Hardware](https://github.com/ckb-next/ckb-next/wiki/Supported-Hardware) page for the complete device list.

## Build and install

ckb-next consists of a daemon (`ckb-next-daemon`, runs as root and talks to the devices) and a GUI (`ckb-next`, runs as your user). Both are built with CMake. Qt 6 is preferred; Qt 5.12 or newer also works.

### 1. Get the source

```sh
git clone --branch k70-pro-tkl-support https://github.com/aDefaultUser/ckb-next.git
cd ckb-next
```

### 2. Install the build dependencies

These package lists match the ones used by this repository's CI.

**Arch Linux / CachyOS**

```sh
sudo pacman -S --needed base-devel cmake libsystemd zlib libpulse libxcb xcb-util-wm \
    qt6-base quazip-qt6 qt6-tools qt6-wayland wayland-protocols
```

**Debian 12+ / Ubuntu 24.04+ (Qt 6)**

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-base-private-dev qt6-tools-dev \
    qt6-wayland qt6-wayland-dev libquazip1-qt6-dev libudev-dev zlib1g-dev libpulse-dev \
    libxcb1-dev libxcb-ewmh-dev libxcb-screensaver0-dev wayland-protocols
```

**Ubuntu 22.04 (Qt 5)**

```sh
sudo apt install build-essential cmake qtbase5-dev qttools5-dev libqt5x11extras5-dev \
    libdbusmenu-qt5-dev libquazip5-dev libudev-dev zlib1g-dev libpulse-dev \
    libxcb1-dev libxcb-ewmh-dev libxcb-screensaver0-dev
```

**Fedora**

```sh
sudo dnf install gcc gcc-c++ make cmake glibc qt6-qtbase-devel qt6-qttools-devel qt6-linguist \
    qt6-qtwayland-devel quazip-qt6-devel systemd-devel zlib-devel pulseaudio-libs-devel \
    libxcb-devel xcb-util-devel xcb-util-wm-devel wayland-devel wayland-protocols-devel
```

### 3. Build

```sh
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DSAFE_INSTALL=ON \
    -DSAFE_UNINSTALL=ON
cmake --build build --parallel
```

If CMake stops because the Wayland `ext-idle-notify-v1` protocol isn't found (`wayland-protocols` is missing or too old), either install `wayland-protocols` or add `-DUSE_WAYLAND=OFF`. That option only disables Wayland idle detection; everything else keeps working.

### 4. Install and run

```sh
sudo cmake --build build --target install
sudo systemctl enable --now ckb-next-daemon
ckb-next
```

The GUI also starts minimized to the tray with `ckb-next --background`, and `ckb-next --help` lists the other command line options. To remove ckb-next again, run `sudo cmake --build build --target uninstall`.

### Important information regarding macOS

macOS is no longer officially supported. For more information, please refer to upstream [issue #660](https://github.com/ckb-next/ckb-next/issues/660).

## Documentation and help

The upstream wiki remains the best reference for general usage:

- [Linux Installation](https://github.com/ckb-next/ckb-next/wiki/Linux-Installation)
- [Troubleshooting](https://github.com/ckb-next/ckb-next/wiki/Troubleshooting)
- [Known Issues](https://github.com/ckb-next/ckb-next/wiki/Known-issues)
- [Contributing](https://github.com/ckb-next/ckb-next/wiki/Contributing)
- [Community Pipe Animation Scripts](https://github.com/ckb-next/ckb-next/wiki/Community-Pipe-Scripts)

For problems specific to this fork (K70 PRO RGB TKL, magnetic switches, 8000 Hz polling or the new interface), please open an issue on [this repository](https://github.com/aDefaultUser/ckb-next/issues). For everything else, the upstream community is on [GitHub](https://github.com/ckb-next/ckb-next/issues) and in the `#ckb-next` channel at [irc.libera.chat](https://web.libera.chat/?channels=#ckb-next).

Please be appreciative, humble and kind to each other. Maintainers reserve the right to modify or remove issues, pull requests and comments that are denunciating, off-topic, harmful, hateful or otherwise inappropriate.

## License

ckb-next is free software, licensed under the [GNU General Public License, version 2](LICENSE). Copyright © 2014-2016 ccMSC and © 2017 onward the ckb-next development team.
