# Build the firmware

This page is for developers. If you only want to install a finished release, use the
[installation guide](https://spojboard.xbco.cz/docs/flash/).

## Requirements

| Tool | Version | Note |
|---|---|---|
| Git | Any | The fonts are in a submodule |
| Python | 3.11 | The version that the release workflow uses |
| PlatformIO Core | 6.2.0 or later | The pinned ESP32 platform needs it |

PlatformIO downloads the ESP32 platform (55.03.313, Arduino core 3.3.13) and all libraries. Every
version is fixed in [`platformio.ini`](../platformio.ini).

```bash
pip install 'platformio==6.2.0'
pio --version
```

## Get the source

```bash
git clone --recurse-submodules https://github.com/xbach/spojboard-firmware.git
cd spojboard-firmware
```

If the build cannot find a `DepartureMono*.h` file, the submodule is missing. Run:

```bash
git submodule update --init --recursive
```

## Environments

| Environment | Board |
|---|---|
| `matrixportal_s3` | Adafruit MatrixPortal ESP32-S3 |
| `esp32_s3_n8r2` | ESP32-S3 DevKitC-1 N8R2, see [GENERIC_ESP32S3.md](GENERIC_ESP32S3.md) |
| `native` | No board. Runs the tests on your computer |

One binary per board supports every [panel arrangement](CONFIGURATION.md#panel-arrangements).

## Build and upload

1. Build the firmware for your board:

   ```bash
   pio run -e matrixportal_s3
   ```

2. Connect the board with a USB data cable.
3. Upload the firmware:

   ```bash
   pio run -e matrixportal_s3 -t upload
   ```

4. Open the serial log (115200 baud):

   ```bash
   pio device monitor
   ```

Always give `-e <env>` when you upload. Without it, PlatformIO builds and uploads for both boards.

The device stores its board type at the first start. If you upload the firmware of the other board
later, the device stops at startup. See
[FIRMWARE-HARDWARE MISMATCH](TROUBLESHOOTING.md#firmware-hardware-mismatch).

## Run the tests

```bash
pio test -e native
```

The tests need no board, because they cover only the modules without Arduino code. The list is in
[ARCHITECTURE.md](ARCHITECTURE.md#modules-with-host-tests).

## Firmware file for manual updates

Each build copies the firmware to `dist/`:

```text
dist/spojboard-<board>-r<release>-<build id>[-dirty].bin
```

| Part | Meaning |
|---|---|
| `<board>` | `matrixportal_s3` or `esp32_s3_n8r2` |
| `<release>` | `FIRMWARE_RELEASE` in `src/config/AppConfig.h` |
| `<build id>` | First 8 characters of the Git commit |
| `-dirty` | The source had changes that were not committed |

To install the file over Wi-Fi:

1. Open `http://<device>/update`.
2. Select the `.bin` file for your board.
3. Press **Upload Firmware**.

Or send it with curl:

```bash
curl -F firmware=@dist/<file>.bin http://<device>/update
```

If a device password is set, add `-u spojboard`. See
[Device password](REST_API.md#device-password).

## Build script

`build.sh` builds the firmware and lists the files in `dist/`.

| Command | Effect |
|---|---|
| `./build.sh` | Build both boards |
| `./build.sh -e matrixportal_s3` | Build one board |
| `./build.sh -c` | Delete old `.bin` files in `dist/` first |
| `./build.sh -h` | Show the help |

## Releases

A Git tag that starts with `r` (for example `r10`) starts the workflow in
[`.github/workflows/release.yml`](../.github/workflows/release.yml). It runs the tests, builds both
boards and publishes a GitHub release with the `.bin` files.

## Add a board

If only the wiring is different, do not add an environment. Use the
[custom pin map](CONFIGURATION.md#hardware-tab) instead.

If the flash size, the partitions or the USB mode are different:

1. Copy an environment in `platformio.ini`.
2. Set `custom_hardware_variant`, `HARDWARE_VARIANT`, `HARDWARE_NAME` and `HARDWARE_DISPLAY_NAME`.
3. Set the default pins in `src/config/AppConfig.h`.
4. Set the default colour order in `hwDefaultRgbOrder()` in the same file.
5. Add the environment to `default_envs` in `platformio.ini`.
6. Add it to `VARIANTS` in `build.sh`.
7. Add a `pio run -e <your env>` line to the build step in `.github/workflows/release.yml`.
8. Run `pio run -e <your env>`.

## Flash layout

The board needs 8 MB of flash. [`partitions_custom.csv`](../partitions_custom.csv) defines:

| Partition | Size | Content |
|---|---|---|
| `nvs` | 20 KB | Settings |
| `otadata` | 8 KB | Which firmware slot starts |
| `app0`, `app1` | 2 MB each | Two firmware slots, for updates |
| `spiffs` | 4032 KB | Not used |
