# SpojBoard - Smart Panel for Onward Journeys

SpojBoard is a small LED display for live public transport departures. This repository has the
firmware for ESP32-S3 boards with HUB75 panels.

![SpojBoard with three departures](docs/images/spojboard-device.jpg)

**To build or set up a SpojBoard, go to
[spojboard.xbco.cz](https://spojboard.xbco.cz/).** This page is for developers.

| I want to | Page |
|---|---|
| choose the parts and assemble a device | [Build guide](https://spojboard.xbco.cz/build/) |
| install the firmware without a build | [Installation](https://spojboard.xbco.cz/docs/flash/) |
| connect the device to Wi-Fi and select a stop | [Getting started](https://spojboard.xbco.cz/docs/getting-started/) |
| solve a problem | [Troubleshooting](https://spojboard.xbco.cz/docs/troubleshooting/) |

## Features

- Departures from up to 12 stops in Prague (Golemio) or Berlin (BVG), or from your own server (MQTT)
- Settings page in the browser
- Line colours, platform numbers or arrows, and two departure times per line
- Weather, service alerts (infotext) and rest mode
- Firmware updates from GitHub, with a checksum
- HTTP API for scripts and Home Assistant

## Supported hardware

| Board | Environment | Wiring |
|---|---|---|
| [Adafruit MatrixPortal ESP32-S3](https://www.adafruit.com/product/5778) | `matrixportal_s3` | Plug in the panel cable |
| ESP32-S3 DevKitC-1 N8R2 | `esp32_s3_n8r2` | [Connect 13 or 14 signal wires](docs/GENERIC_ESP32S3.md) |

| Panels | Pixels |
|---|---|
| Two 64x32 | 128x32 |
| Four 64x32, in a 2x2 grid | 128x64 |
| Two 64x64, or one 128x64 | 128x64 |

## Build

You need Git and [PlatformIO](https://platformio.org/) 6.2.0 or later.

```bash
git clone --recurse-submodules https://github.com/xbach/spojboard-firmware.git
cd spojboard-firmware
pio run -e matrixportal_s3
```

To upload the firmware and run the tests, see [docs/BUILD.md](docs/BUILD.md).

## Documentation

| Page | Content |
|---|---|
| [BUILD.md](docs/BUILD.md) | Build, upload, tests, firmware file for manual updates |
| [CONFIGURATION.md](docs/CONFIGURATION.md) | All settings, limits and panel arrangements |
| [WIRING.md](docs/WIRING.md) | Pin map, power, wrong colours |
| [GENERIC_ESP32S3.md](docs/GENERIC_ESP32S3.md) | ESP32-S3 board without a HUB75 connector |
| [REST_API.md](docs/REST_API.md) | HTTP API and device password for scripts |
| [MQTT.md](docs/MQTT.md) | Departures from your own server, Home Assistant example |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | Tasks, data flow, memory |
| [FONTS.md](docs/FONTS.md) | Characters, conversion, new fonts |
| [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | Build errors, serial log, restart reasons, error messages |
| [CHANGELOG.md](CHANGELOG.md) | Changes in each release |

## Licence

[GPL-3.0](LICENSE)

## Credits

- [Golemio](https://api.golemio.cz) - Prague open data
- [Open-Meteo](https://open-meteo.com/) - weather data
- [ESP32-HUB75-MatrixPanel-DMA](https://github.com/mrcodetastic/ESP32-HUB75-MatrixPanel-DMA) - display driver
- [Adafruit GFX Library](https://github.com/adafruit/Adafruit-GFX-Library) - graphics
- [Departure Mono](https://departuremono.com/) by Helena Zhang and Tobias Fried
  ([source](https://github.com/rektdeckard/departure-mono), MIT) - typeface of the
  [fonts](https://github.com/xbach/matrix-fonts)
- [Michel Deslierres](https://sigmdel.ca/michel/program/misc/gfxfont_8bit_en.html) - UTF-8 to ISO-8859-2 conversion
- [Petr Brouzda](https://github.com/petrbrouzda/fontconvert8-iso8859-2) - font converter
- [Adafruit GFX Font Customiser](https://tchapi.github.io/Adafruit-GFX-Font-Customiser/) by tchapi - font editor
- [Claude Code](https://claude.ai/code) - AI-assisted development
