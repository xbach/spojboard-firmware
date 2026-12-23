# Settings reference

This page lists all settings with their ranges and defaults. For help with them, read the
[settings guide](https://spojboard.xbco.cz/docs/settings/).

Open the settings page at `http://<device>/`. The **Field** column has the form field names for
[`POST /save`](REST_API.md#post-save). The ranges are defined in `configClamp()` in
`src/config/ConfigJson.cpp`. If a number is outside its range, the device saves the nearest allowed
value. On the **Hardware** tab, it ignores such a value and keeps the stored one.

Text lengths are in bytes. A letter with an accent uses 2 bytes.

## When the device restarts

The device restarts after you save a change to one of these:

- Wi-Fi name or password
- transit provider
- panel arrangement or panel wiring
- any setting in setup mode

Other changes work immediately.

In setup mode, the settings page shows only the tabs **Connection**, **Hardware** and **System**.

## Connection tab

| Setting | Field | Range | Default |
|---|---|---|---|
| WIFI SSID | `ssid` | up to 63 bytes. The network must use 2.4 GHz | none |
| WIFI PASSWORD | `password` | up to 63 bytes. Empty keeps the stored password | none |
| TRANSIT PROVIDER | `city` | `Prague`, `Berlin`, `MQTT` | `Prague` |

## Transit Data tab

The tab shows only the fields of the selected provider.

### Prague (Golemio)

| Setting | Field | Range | Default |
|---|---|---|---|
| API KEY | `api_key` | up to 511 bytes. Empty keeps the stored key | none |
| STOP IDS | `prague_stops` | 1 to 12 stop IDs, separated by commas | `U693Z2P` |

### Berlin (BVG)

| Setting | Field | Range | Default |
|---|---|---|---|
| STOP IDS | `berlin_stops` | 1 to 12 numeric stop IDs, separated by commas | none |

Find stop IDs with the [stop search](https://spojboard.xbco.cz/docs/station-search/). A stop ID
can have up to 15 characters, and the whole list up to 143.

### MQTT

The message format is in [MQTT.md](MQTT.md).

| Setting | Field | Range | Default |
|---|---|---|---|
| BROKER ADDRESS | `mqtt_broker` | up to 127 bytes | none |
| PORT | `mqtt_port` | 1 to 65535 | 1883 |
| USERNAME (optional) | `mqtt_user` | up to 63 bytes | none |
| PASSWORD (optional) | `mqtt_pass` | up to 63 bytes. Empty keeps the stored password | none |
| REQUEST TOPIC | `mqtt_req_topic` | up to 63 bytes | none |
| RESPONSE TOPIC | `mqtt_resp_topic` | up to 63 bytes | none |
| ETA MODE | `mqtt_eta_mode` | `0` Timestamp Mode, `1` ETA Mode | `0` |
| LINE NUMBER FIELD | `mqtt_fld_line` | up to 31 bytes | `line` |
| DESTINATION FIELD | `mqtt_fld_dest` | up to 31 bytes | `dest` |
| ETA FIELD (minutes) | `mqtt_fld_eta` | up to 31 bytes | `eta` |
| TIMESTAMP FIELD (unix) | `mqtt_fld_time` | up to 31 bytes | `dep` |
| PLATFORM FIELD (optional) | `mqtt_fld_plat` | up to 31 bytes | `plt` |
| AC FLAG FIELD (optional) | `mqtt_fld_ac` | up to 31 bytes | `ac` |

### All providers

| Setting | Field | Range | Default |
|---|---|---|---|
| API REFRESH INTERVAL (seconds) | `refresh` | 10 to 300 | 60 |
| MIN DEPARTURE TIME (minutes) | `min_dep_time` | 0 to 30 | 3 |

The display hides a departure that leaves in fewer minutes than **MIN DEPARTURE TIME**.

### Required settings

If a required setting is empty, the display shows `Setup Required` and the address of the
settings page.

| Provider | Required |
|---|---|
| Prague | API key, stop IDs |
| Berlin | stop IDs |
| MQTT | broker address, both topics, line field, destination field |

## Display tab

| Setting | Field | Range | Default |
|---|---|---|---|
| BRIGHTNESS | `brightness` | 0 to 255 | 90 |
| NUMBER OF DEPARTURES | `num_deps` | 1 to 3 (128x32) or 1 to 7 (128x64) | 3 |
| LANGUAGE | `language` | `en`, `cs`, `de`. Changes the name of the day | `en` |
| Show platform number | `show_platform` | on, off | off |
| Enable scrolling | `scroll_enabled` | on, off. Scrolls a long destination | off |
| Show multiple departure times | `show_multi_times` | on, off. Shows the next two departures of a line in one row | off |
| Line Colors | `line_color_map` | up to 255 bytes | see below |
| Platform Symbols | `platform_symbol_map` | up to 255 bytes | none |

### Line colours

Format of `line_color_map`: `PATTERN=COLOUR,PATTERN=COLOUR`.

Colours: `RED`, `GREEN`, `BLUE`, `YELLOW`, `ORANGE`, `PURPLE`, `CYAN`, `WHITE`.

Default:

```text
A=GREEN,B=YELLOW,C=RED,*=WHITE,1*=WHITE,2*=WHITE,5*=PURPLE,1**=PURPLE,2**=PURPLE,S*?=BLUE,9*?=CYAN,*???=YELLOW
```

| Sign | Meaning | Example |
|---|---|---|
| `*` | exactly one character | `9*` matches `91`, not `9` and not `910` |
| `?` | one optional character. Use it only after `*` | `S*?` matches `S9` and `S49` |

Rules:

1. Put `*` and `?` only at the end of a pattern.
2. Patterns are not case-sensitive.
3. A pattern without wildcards is used first, then a pattern with only `*`, then a pattern with `?`.
4. If two patterns of the same kind match, the first one in the list is used.
5. If no pattern matches, the line is white.
6. If you save an empty list, the device uses the default list.

### Platform symbols

Format of `platform_symbol_map`: `MATCH=DIRECTION` or `MATCH=DIRECTION:COLOUR`, separated by commas.
Example: `B=3:RED,ID:U693Z2P=7`. The arrows need **Show platform number**. `MATCH` is one of these:

- a platform value, for example `B`
- `ID:` and a stop ID, for example `ID:U693Z2P` (Prague and Berlin only)

The device compares the platform value first, then the stop ID.

| Direction | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Arrow | N | NE | E | SE | S | SW | W | NW |

`COLOUR` is one of the names from [Line colours](#line-colours). Without a colour, or with an unknown
one, the arrow is cyan. Do not put spaces in an entry. If the direction is not `1` to `8`, the device
skips the entry.

## Optional tab

| Setting | Field | Range | Default |
|---|---|---|---|
| Enable weather display | `weather_enabled` | on, off | off |
| LATITUDE | `weather_lat` | -90 to 90 | 50.0755 |
| LONGITUDE | `weather_lon` | -180 to 180 | 14.4378 |
| REFRESH INTERVAL (minutes) | `weather_refresh` | 5 to 120 | 15 |
| TIME PERIODS (rest mode) | `rest_periods` | `HH:MM-HH:MM`, separated by commas, up to 255 bytes | none |
| Enable debug mode | `debug_mode` | on, off. Writes more detail to the serial log | off |

The weather comes from Open-Meteo and needs no API key. If the latitude or the longitude
is exactly 0, there are no regular weather updates.

### Rest mode

In rest mode the display is dark and the device stops its regular requests, but a refresh or a save
can still start one. The settings page still works. When rest mode ends, the device fetches new data.

- Format: `23:00-07:00,12:00-13:00`. A period can go past midnight.
- The start time is included. The end time is not.
- A period that is not valid is ignored.
- The device checks the periods at startup, after a save, and at :00 and :30 of each hour, so a period
  from `22:45` starts at 23:00.
- The rest mode button overrides the schedule until a period starts or ends.

## Hardware tab

| Setting | Field | Range | Default |
|---|---|---|---|
| ARRANGEMENT | `panel_geom` | `1`, `2`, `3`, see [Panel arrangements](#panel-arrangements) | `1` |
| RGB CHANNEL ORDER | `hw_rgb_order` | `0` RGB, `1` RBG, `2` GRB, `3` GBR, `4` BRG, `5` BGR | see below |
| PANEL DRIVER CHIP | `hw_driver` | `0` SHIFTREG, `1` FM6124, `2` FM6126A, `3` ICN2038S, `4` MBI5124, `5` DP3246 | `0` |
| Use a custom pin map | `hw_custom_pins` | on, off | off |
| 14 pins | `hw_r1` `hw_g1` `hw_b1` `hw_r2` `hw_g2` `hw_b2` `hw_a` `hw_b` `hw_c` `hw_d` `hw_e` `hw_lat` `hw_oe` `hw_clk` | GPIO 0 to 48 | [pin map](WIRING.md#pin-map) |

Default colour order:

| Board | 64x32 panels | 64x64 or 128x64 panels |
|---|---|---|
| MatrixPortal ESP32-S3 | `RBG` | `RGB` |
| ESP32-S3 N8R2 | `RGB` | `RGB` |

The default applies only while no order is stored. If you change to panels of another height,
check the order with the [test pattern](WIRING.md#wrong-colours).

A custom pin map is not valid if one of these is true:

- two signals use the same GPIO
- a GPIO is 22 to 25 (the chip does not have them)
- a GPIO is 26 to 32 (used by the flash memory)

If a pin map is not valid, the device saves it but uses the built-in map. A GPIO above 48 is not
saved, and the pin keeps its stored value.

| Button | Effect |
|---|---|
| Test pattern | Shows three bars with the letters R, G and B |
| Restore built-in wiring & reboot | Resets pin map, colour order and driver chip, then restarts |

## System tab

| Function | What it does |
|---|---|
| Device password | Protects the settings page and the API. 8 to 32 bytes, off by default. See [Device password](REST_API.md#device-password) |
| Download Backup | Saves all settings as a JSON file, except the device password |
| Restore & Reboot | Loads a backup file. Two tick boxes also restore the panel arrangement and the panel wiring |
| Check for Updates | Looks for a new release on GitHub. Not shown in setup mode |
| Manual Firmware Upload | Installs a `.bin` file. Not shown in setup mode |
| Reboot Device | Restarts the device |
| Factory Reset | Erases the settings. Type `RESET` first. Two tick boxes keep the Wi-Fi settings, or the panel arrangement and wiring |

A backup file contains the Wi-Fi password, the MQTT password and the API keys as plain text. Do not
publish it.

The panel wiring is restored only from a backup of the same board type.

## Ticker page

The `$` button in the page header opens `/ticker`. The display then shows a price chart instead of
departures.

| Setting | Field | Range | Default |
|---|---|---|---|
| SYMBOL | `ticker_symbol` | up to 15 bytes, for example `AAPL` | `BTC/USD` |
| CANDLE INTERVAL | `ticker_interval` | `1h`, `4h`, `1day` | `1day` |
| API KEY | `ticker_api_key` | up to 63 bytes. A Twelve Data key | none |
| REFRESH INTERVAL (seconds) | `ticker_refresh` | 120 to 600 | 120 |

## Fixed limits

You cannot change these values on the settings page.

| Limit | Value |
|---|---|
| Stops | 12 |
| Departures read per stop | 12 (Prague), 10 (Berlin) |
| Departures in memory, all stops | 24 |
| Check of the rest mode periods | at startup, after a save, at :00 and :30 of each hour |
| How far ahead departures are read | 120 minutes (Prague, Berlin) |
| Pause between two stops | 1 second |
| Recalculation of the minutes on the display | every 10 seconds |
| Retry after an error at one or more stops | 15 seconds, or the refresh interval if that is shorter |
| Retry after a weather error | 60 seconds |
| Maximum age of the weather on the display | 30 minutes |
| Line name | 7 bytes, 4 characters visible |
| Destination | 63 bytes |
| Platform on the display | 3 characters |
| Service alerts (infotext) | 511 bytes |
| Backup file for a restore | 8192 bytes |
| Time zone | Central European Time, with summer time |
| Time server | `pool.ntp.org` |

## Panel arrangements

| Value | Name on the page | Panels | Pixels | Rows |
|---|---|---|---|---|
| `1` | 128x32 - 2x 64x32 panels, chained | Two 64x32, side by side | 128x32 | 3 |
| `2` | 128x64 - 4x 64x32 panels, 2x2 grid | Four 64x32, two rows of two | 128x64 | 7 |
| `3` | 128x64 - 2x 64x64 chained, or one 128x64 module | Two 64x64, side by side, or one 128x64 | 128x64 | 7 |

"Rows" is the maximum number of departures. The bottom line of the display is always the status bar.

Two arrangements have 128x64 pixels, so count the panels to select the right one. A wrong arrangement
shows a scrambled image but does no damage.

### 2x2 grid

The four 64x32 panels are one chain. Seen from the front:

```text
 [ 2 ] <- [ 1 ] <- board
   |
   v
 [ 3 ] -> [ 4 ]
```

1. Connect the board to the input of the top right panel (1).
2. Connect panel 1 to panel 2, top left.
3. Connect panel 2 to panel 3, bottom left.
4. Connect panel 3 to panel 4, bottom right.

The two bottom panels are upside down compared with the two top panels. In the code this chain is
`CHAIN_TOP_RIGHT_DOWN`.

### Two 64x64 panels or one 128x64 module

Both use arrangement `3`. See
[A single 128x64 module](WIRING.md#a-single-128x64-module).
