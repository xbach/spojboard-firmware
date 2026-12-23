# Wiring

This page has the pin map, the power supply and the colour settings. For step-by-step assembly with
pictures, read the [wiring guide](https://spojboard.xbco.cz/docs/wiring/).

- **MatrixPortal ESP32-S3:** plug the panel cable into the HUB75 connector. There are no signal wires
  to connect.
- **ESP32-S3 N8R2:** connect each wire as shown in the pin map. See also
  [GENERIC_ESP32S3.md](GENERIC_ESP32S3.md).

## Pin map

Both boards use the same pin map.

| HUB75 signal | GPIO | HUB75 signal | GPIO |
|---|---|---|---|
| R1 | 42 | A | 45 |
| G1 | 41 | B | 36 |
| B1 | 40 | C | 48 |
| GND | GND | D | 35 |
| R2 | 38 | CLK | 2 |
| G2 | 39 | LAT | 47 |
| B2 | 37 | OE | 14 |
| E | 21 | GND | GND |

Follow the signal names, because wire colours differ between cables.

If your wiring uses other pins, turn on
[Use a custom pin map](CONFIGURATION.md#hardware-tab) on the **Hardware** tab.

### The E line

| Panel height | E line |
|---|---|
| 32 pixels (64x32 panels, the 2x2 grid too) | Not used |
| 64 pixels (64x64 panels, 128x64 modules) | Required |

A 64-pixel panel without the E line shows the same image in both halves.

The HUB75 connector of the MatrixPortal ESP32-S3 carries the E line, and two 64x64 panels were tested
on this board without soldering. Other panels can have the E line on pin 16. If your panel shows the
same image in both halves, compare its data sheet with the "address E" jumper in the
[Adafruit guide](https://learn.adafruit.com/adafruit-matrixportal-s3/pinouts).

## HUB75 connector

```text
 R1  G1  B1  GND R2  G2  B2  E
 A   B   C   D   CLK LAT OE  GND
```

## Power

| Fact | Value |
|---|---|
| Voltage | 5 V |
| Supply, minimum | 2 A |
| Supply, recommended | 3 A |
| Average current, brightness 90 | 0.3 A |
| Highest current with departure text, brightness 255 | 0.7 A |
| Short peaks, for example while Wi-Fi connects | 1.6 A |

The currents were measured with departure text on the display. An image with many white pixels needs
much more.

**MatrixPortal ESP32-S3**

1. Connect the panel power cable to the screw terminals of the board (5V and GND).
2. Connect the USB-C power supply to the board.

**ESP32-S3 N8R2**

1. Connect the panel power cable to a separate 5 V supply.
2. Connect GND of the supply to GND of the board.
3. Power the board with USB.

Do not power the panels from the ESP32 board's 5V pin. It cannot supply enough current, and the
board restarts.

## Panel arrangements

Select the panels that you use on the **Hardware** tab, in **ARRANGEMENT**. The table and the cable
order of the 2x2 grid are in
[CONFIGURATION.md](CONFIGURATION.md#panel-arrangements).

### A single 128x64 module

For one 128x64 module with one HUB75 connector, select
`128x64 - 2x 64x64 chained, or one 128x64 module`. For the driver, one 128x64 module and two chained
64x64 panels are the same.

Some 128x64 modules use a different scan order and show an image with mixed rows. The firmware does
not support them, and no setting corrects the image.

## Wrong colours

If the image is sharp but the colours are wrong, do not change the wires. Change **RGB CHANNEL
ORDER**. The steps are in the
[troubleshooting guide](https://spojboard.xbco.cz/docs/troubleshooting/).

- The colour order applies to both halves of the panel (`R1 G1 B1` and `R2 G2 B2`).
- If only one half is wrong, use the custom pin map. Exchange the two wrong pins there.
- The default order for each board is in [CONFIGURATION.md](CONFIGURATION.md#hardware-tab).

## Which setting solves which problem

| What you see | What to do |
|---|---|
| Wrong colours on the whole display | Change **RGB CHANNEL ORDER** |
| Wrong colours on the top half only, or on the bottom half only | Turn on the custom pin map and exchange the two wrong pins |
| Dark display, or weak copies of the image (ghosting) | Check the power. Then try another **PANEL DRIVER CHIP** |
| Parts of the image in the wrong place | Select the right **ARRANGEMENT** |
| Top and bottom half show the same image | Check the [E line](#the-e-line) |
| Mixed rows on a 128x64 module | The module is not supported |
| Flickering | Check that all GND wires are connected. On an ESP32-S3 N8R2, add a [level shifter](GENERIC_ESP32S3.md#level-shifter) |

If a wrong setting makes the display dark, open the settings page and press **Restore built-in
wiring & reboot**. This also works in setup mode.
