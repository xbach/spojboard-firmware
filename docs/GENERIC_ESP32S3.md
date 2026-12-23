# Generic ESP32-S3 board

The firmware also runs on an ESP32-S3 DevKitC-1 N8R2 with HUB75 panels. You connect the signal wires
yourself, because this board has no HUB75 connector.

## Requirements

| Part | Requirement |
|---|---|
| Board | ESP32-S3 with 8 MB of flash or more. PSRAM is not used |
| Free pins | 13 for 32-pixel-high panels, 14 for 64-pixel-high panels |
| Power | Separate 5 V supply for the panels, see [Power](WIRING.md#power) |
| Level shifter | Recommended, see [below](#level-shifter) |

Only the N8R2 board is supported. Other ESP32-S3 boards with 8 MB of flash can work, but the
project does not test them.

## Set up the board

1. Connect the panel as shown in the [pin map](WIRING.md#pin-map).
2. Build and upload the environment `esp32_s3_n8r2`. See [BUILD.md](BUILD.md#build-and-upload).
3. Open the settings page and select your [panel arrangement](CONFIGURATION.md#panel-arrangements).
4. Press **Test pattern** and check the [colours](WIRING.md#wrong-colours).

The firmware does not detect the board. If you install the wrong binary later, the device stops at
startup. See
[FIRMWARE-HARDWARE MISMATCH](TROUBLESHOOTING.md#firmware-hardware-mismatch).

## Use other pins

You do not need your own build. Set the pins on the **Hardware** tab:

1. Turn on **Use a custom pin map**.
2. Type the 14 GPIO numbers.
3. Save. The device restarts.
4. Press **Test pattern**.

| GPIO | Use |
|---|---|
| 0 | Avoid. It is the BOOT button |
| 19, 20 | Avoid. They are the USB data pins |
| 22 to 25 | Not possible. The chip does not have them |
| 26 to 32 | Not possible. The flash memory uses them |
| 49 and higher | Not possible. The chip does not have them |

The rules for a valid pin map are in [CONFIGURATION.md](CONFIGURATION.md#hardware-tab).

## Level shifter

The ESP32-S3 has 3.3 V signals, but HUB75 panels are made for 5 V. Many panels work with 3.3 V, and
some flicker or stay dark.

For reliable operation, put 74AHCT245 level shifters between the board and the panel. One chip has 8
channels, so 13 or 14 signals need two chips. The MatrixPortal ESP32-S3 has level shifters on the
board.
