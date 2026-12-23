# Technical troubleshooting

This page is for developers: build errors, serial log, restart reasons and error messages. For help
with Wi-Fi, stops, the display or the settings page, read the
[troubleshooting guide](https://spojboard.xbco.cz/docs/troubleshooting/). For wrong colours and a
scrambled image, read [WIRING.md](WIRING.md#which-setting-solves-which-problem). For MQTT, read
[MQTT.md](MQTT.md#error-messages).

## Build errors

| Problem | Solution |
|---|---|
| `DepartureMono*.h: No such file or directory` | Run `git submodule update --init --recursive` |
| PlatformIO cannot install the ESP32 platform | Run `pio --version`. If it is older than 6.2.0, run `pip install 'platformio==6.2.0'` |
| `src/fonts/*.h` contains only a path | Git did not create symbolic links (Windows). Run `git config core.symlinks true`, then clone again |
| Firmware for both boards is uploaded | Add `-e <env>` to the command, see [BUILD.md](BUILD.md#build-and-upload) |

## Serial log

1. Connect the board with a USB data cable.
2. Run `pio device monitor`. The speed is 115200 baud.
3. For more detail, turn on **Enable debug mode** on the **Optional** tab.

Most lines start with the time since startup, in milliseconds. The first lines after startup and the
fatal errors have no time.

Before you publish a log, remove these:

- the name of your Wi-Fi
- the name and the password of the setup network (`SSID:` and `Password:`)
- the coordinates in the line `Weather: URL:`
- the address of your MQTT broker

| Line | Meaning |
|---|---|
| `Restart reason: ...` | Why the device started, see [Restart reasons](#restart-reasons) |
| `WiFi: Connecting to ...` | Start of the Wi-Fi connection |
| `WiFi: Connection failed!` | No connection after 20 attempts. The device starts setup mode |
| `NTP SYNC FAILED` | The clock is not set. The minutes on the display are wrong |
| `API: Client error 401 - no retry` | Golemio does not accept the API key |
| `API: Client error 429 - no retry` | Too many requests. Increase the refresh interval, or use fewer stops |
| `API: Failed after 3 attempts for stop ...` | Golemio did not send departures for this stop. The line ends with the HTTP code |
| `BVG API: HTTP error ... (attempt 1/3)` | BVG did not send departures |
| `TLS: no verified connection to ...` | No connection, or the certificate is not valid. This happens in networks that replace certificates |
| `STATUS: WiFi=... \| AP=... \| Deps=... \| Heap=...` | State, every 60 seconds. `Heap` is the free memory |

If the device has no departures and cannot read them, the display shows `API Error` and
`Fix at: <address>`. The HTTP code is in the serial log.

### Memory lines

```text
MEM@post_fetch: Free=... Min=... Internal=... MaxBlock=... PSRAM=... StackMin=...
```

| Value | Meaning, in bytes |
|---|---|
| `Free` | Free memory now |
| `Min` | Lowest free memory since startup |
| `Internal` | Free internal memory |
| `MaxBlock` | Largest free block |
| `PSRAM` | Free PSRAM. The firmware does not use it |
| `StackMin` | Stack that the current task never used |

The names after `MEM@` are `boot`, `display_init`, `post_fetch`, `weather_start`, `weather_complete`,
`ticker_start`, `ticker_complete`, `github_check` and `github_download`.

## Restart reasons

The restart reason is in the serial log and on the **System** tab, in **Last Restart**. After a fault,
the display also shows it for 4 seconds, with the free memory and the largest free block.

Normal reasons:

| Text | Meaning |
|---|---|
| `power on` | The power was switched on |
| `reset button` | The RESET button was pressed |
| `software restart` | The firmware restarted itself, for example after a change of settings or an update |
| `USB reset` | A computer restarted the board over USB |
| `JTAG reset` | A debugger restarted the board |
| `SDIO reset` | A host chip restarted the board |
| `deep sleep` | The chip woke up from deep sleep. The firmware does not use deep sleep |

Faults:

| Text | Meaning | What to do |
|---|---|---|
| `low voltage` | The supply voltage was too low | Use a 5 V supply with 2 A or more. Check the cables, see [Power](WIRING.md#power) |
| `power glitch` | The supply voltage changed for a very short time | As for `low voltage` |
| `crash` | The firmware stopped with an error | Save the serial log. `pio device monitor` shows the place in the code |
| `interrupt watchdog`, `task watchdog`, `watchdog` | The firmware did not respond in time | Save the serial log |
| `CPU lockup` | The processor stopped | Save the serial log |
| `eFuse error` | The chip could not read its fixed settings | If it happens again, replace the board |
| `unknown` | The chip gives no reason | Save the serial log |

## FIRMWARE-HARDWARE MISMATCH

The device stores its board type at the first start. If the firmware is for another board, the device
stops, so the display stays dark and there is no Wi-Fi. The serial log shows:

```text
FATAL ERROR: FIRMWARE-HARDWARE MISMATCH!
```

A factory reset does not change the stored board type.

1. Connect the board with a USB data cable.
2. Upload the firmware for your board, see [BUILD.md](BUILD.md#build-and-upload).

If the first firmware on the board was the wrong one, the stored board type is wrong too. In that
case, erase the flash memory first. This also deletes all settings:

```bash
pio run -e <env> -t erase
```

The board now has no firmware, so upload the firmware for your board again (step 2).

## Update errors

If an update fails, the device keeps the installed firmware.

### Check for Updates

| Message | Meaning |
|---|---|
| `Updates not available in AP mode` | The device is in setup mode. Connect it to your Wi-Fi first |
| `Clock not set yet (no NTP), try again later` | The device could not get the time from `pool.ntp.org`. Check that your router allows NTP |
| `No verified connection to GitHub (...)` | No internet connection, or a network that replaces certificates |
| `No releases found` | GitHub has no release |
| `GitHub API access denied`, `Rate limit exceeded, try later` | Too many requests from your network. Try again after one hour |
| `GitHub API error: ...` | GitHub sent another HTTP code |
| `Release payload too large`, `Incomplete response from GitHub`, `Failed to parse GitHub response` | The response could not be read. Try again |
| `No tag_name in release`, `Invalid release tag format` | The release has no valid number |
| `No firmware file found in release` | The release has no file for this board |

### Download

| Message | Meaning |
|---|---|
| `Invalid request parameters`, `Not a SpojBoard release address`, `Invalid download address` | Wrong values in the request, see [`POST /download-update`](REST_API.md#post-download-update) |
| `Not in the latest release for this board, check for updates again` | There is a newer release. Press **Check for Updates** again |
| `This release has no checksum, use the manual upload` | Download the file on a computer and use **Manual Firmware Upload** |
| `No verified connection to the download server (...)`, `Download server error: ...` | Try again |
| `Download was redirected to an unsupported address`, `Too many redirects` | A network device changes the download. Use another network or the manual upload |
| `Not enough memory for the download` | Restart the device and try again |
| `Download was interrupted`, `Download has the wrong size`, `Checksum mismatch, update not installed` | The file is not complete or not correct. Try again |
| `This firmware is for different hardware` | The file is for another board |
| `Could not start the update`, `Could not write the update to flash`, `The update was not accepted` | The flash memory did not accept the file. Restart the device and try again |

### Manual upload

| Message | Meaning |
|---|---|
| `No firmware file received` | The request had no file |
| `Failed to begin OTA update`, `Failed to write OTA data` | The flash memory did not accept the file. Restart the device and try again |
| `OTA update validation failed` | The file is not a complete firmware file. Download it again |
| `Upload aborted` | The connection stopped during the upload |

## Report a problem

Open an [issue](https://github.com/xbach/spojboard-firmware/issues) with this information:

1. The board and the firmware version, from the **System** tab.
2. The panel arrangement.
3. The transit provider and the stop IDs.
4. The serial log, without [private data](#serial-log).
5. A photo, if the problem is on the display.

Do not send a backup file, because it contains your passwords and API keys.
