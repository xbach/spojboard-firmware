# REST API

The device has an HTTP API on port 80. Use it for scripts and home automation.

`<device>` is the IP address or the host name of the device, for example `192.168.1.50` or
`spojboard-A1B2C3`. The **System** tab shows both.

In setup mode, the device opens its own Wi-Fi network. In normal mode, it is connected to your Wi-Fi.

## Routes

| Route | Function | Setup mode |
|---|---|---|
| [`GET /login`](#get-login), [`POST /login`](#post-login) | Sign in | yes |
| [`GET /`](#get-) | Settings page | yes |
| [`POST /save`](#post-save) | Save settings | yes |
| [`POST /refresh`](#post-refresh) | Fetch data now | yes |
| [`POST /reboot`](#post-reboot) | Restart | yes |
| [`POST /clear-config`](#post-clear-config) | Factory reset | yes |
| [`POST /hw-test`](#post-hw-test) | Show the test pattern | yes |
| [`POST /reset-display-pins`](#post-reset-display-pins) | Restore the built-in wiring | yes |
| [`GET /config-export`](#get-config-export) | Download a backup | yes |
| [`POST /config-import`](#post-config-import) | Restore a backup | yes |
| [`POST /rest-mode`](#post-rest-mode) | Switch rest mode | no (`403`) |
| [`GET /demo`](#get-demo), [`POST /start-demo`](#post-start-demo), [`POST /stop-demo`](#post-stop-demo) | Demo mode | yes |
| [`GET /infotext`](#get-infotext), [`POST /set-infotext`](#post-set-infotext), [`POST /clear-infotext`](#post-clear-infotext), [`GET /current-infotext`](#get-current-infotext) | Service alerts (infotext) | yes |
| [`GET /departures`](#get-departures), [`GET /departures-data`](#get-departures-data) | Departures in memory | yes |
| [`GET /ticker`](#get-ticker), [`POST /start-ticker`](#post-start-ticker), [`POST /stop-ticker`](#post-stop-ticker) | Ticker | yes |
| [`POST /ticker-mode`](#post-ticker-mode) | Switch the ticker | no (`403`) |
| [`GET /update`](#get-update), [`POST /update`](#post-update) | Upload a firmware file | no (`403`) |
| [`GET /check-update`](#get-check-update), [`POST /download-update`](#post-download-update) | Update from GitHub | no (`403`) |

## Accepted requests

The device accepts requests only under its own address:

- its IP address (`192.168.4.1` in setup mode)
- its host name, alone or with `.local`, `.lan`, `.home`, `.home.arpa`, `.internal`, `.localdomain`,
  `.fritz.box` or `.speedport.ip`

The device does not announce its name with mDNS, so a name works only if your router resolves it.

| Request | Address of the device | Other address |
|---|---|---|
| `GET` | Accepted | `302` to the IP address of the device |
| `POST` without `Origin` header (curl, Home Assistant) | Accepted | `403` |
| `POST` from a page of the device | Accepted | `403` |
| `POST` from another web page | `403` | `403` |

If you use your own DNS name, a port forward or a proxy, send `POST` requests to the IP address, or
set the `Host` header to the IP address in the proxy.

```json
{"ok": false, "success": false, "error": "Request refused. Open the device at http://192.168.1.50/ and try again."}
```

## Common responses

| Status | Meaning |
|---|---|
| `302` | Redirect. An unknown route goes to `/`, or to `http://192.168.4.1/` in setup mode |
| `401` | The device password is missing or wrong |
| `403` | Wrong address, or not available in setup mode |
| `503` | `Starting up, try again.` The device has not loaded its settings yet |

## Device password

If a device password is set, each route except `/login` needs it. It is off by default, and setup
mode never asks for it. To set it, read the
[settings guide](https://spojboard.xbco.cz/docs/settings/).

| Request without a password | Response |
|---|---|
| Page in a browser (`Accept` starts with `text/html`) | `302` to `/login` |
| Script, curl, Home Assistant | `401` |

```json
{"ok": false, "success": false, "error": "Sign in with the device password first."}
```

A script sends the password with each request, as HTTP Basic login. The user name can be any text:

```bash
curl -u spojboard http://<device>/departures-data
```

In Home Assistant, add `username` and `password`:

```yaml
rest_command:
  spojboard_rest_on:
    url: "http://192.168.1.50/rest-mode"
    method: post
    content_type: "application/json"
    payload: '{"enabled": true}'
    username: spojboard
    password: !secret spojboard_password
```

Rules:

- For scripts, use a password without accented letters, because programs encode them
  differently.
- The fifth wrong password blocks all sign-ins for 30 seconds, and so does each further wrong
  password. During this time, the right password is refused too.
- A successful sign-in at `/login` or a restart sets this counter to zero.
- The browser cookie stays valid after a restart. It ends if the password is set again or removed.
- The cookie belongs to one address, so sign in again if you change from the IP address to the host
  name.
- Sign-in does not last in a frame, such as a Home Assistant webpage card.
- The connection is not encrypted, so someone who records the traffic in your network can read the
  password.

If you forgot the password:

1. Switch off your router.
2. Restart the device. It opens its setup network.
3. Switch the router on again.
4. Join the setup network and open `http://192.168.4.1/`.
5. On the **System** tab, change or remove the password.
6. Wait until your Wi-Fi works again, then press **Save Password & Restart**.

### GET /login

Shows the sign-in page. If no password is set, or the browser is signed in: `302` to `/`.

### POST /login

Form field: `pw`.

| Status | Meaning |
|---|---|
| `302` | Signed in. The response sets the cookie `spojboard` |
| `401` | Wrong password |
| `429` | Too many wrong passwords. `Retry-After` has the number of seconds |

## Settings and device

### GET /

Shows the settings page, including the state of the device.

### POST /save

Saves settings. The body is a form (`application/x-www-form-urlencoded` or `multipart/form-data`). The
fields, ranges and defaults are in [CONFIGURATION.md](CONFIGURATION.md).

The field `tab` selects which settings are saved:

| `tab` | Settings |
|---|---|
| `connection` | [Connection tab](CONFIGURATION.md#connection-tab) |
| `transit` | [Transit Data tab](CONFIGURATION.md#transit-data-tab) |
| `display` | [Display tab](CONFIGURATION.md#display-tab) |
| `optional` | [Optional tab](CONFIGURATION.md#optional-tab) |
| `hardware` | [Hardware tab](CONFIGURATION.md#hardware-tab) |
| `system` | Device password only: `web_password` (8 to 32 bytes), `web_password_confirm` (optional, must be the same), `web_password_remove` (checkbox) |
| `all`, or no `tab` | All tabs. In setup mode only `connection` and `hardware` |

Send all fields of the tab, because a missing field can change a setting.

| Missing field | Effect |
|---|---|
| Checkbox | Off |
| `line_color_map` | Default list |
| `platform_symbol_map` | Empty list |

```bash
curl -d 'tab=optional&weather_enabled=on&weather_lat=50.0755&weather_lon=14.4378&weather_refresh=15&rest_periods=23:00-07:00' \
     http://<device>/save
```

| Status | Meaning |
|---|---|
| `200`, JSON | Saved: `{"success": true, "message": "Configuration saved"}` |
| `200`, HTML | Saved, and the device restarts. See [When the device restarts](CONFIGURATION.md#when-the-device-restarts) |
| `400`, text | More than 12 stop IDs, or the new device password is not accepted. Nothing is saved |
| `500` | Internal error |

If a number is outside its range, the device saves the nearest allowed value. On the `hardware` tab it
keeps the stored value. The response is still `200`.

### POST /refresh

Fetches departures and weather now. Response: `302` to `/`.

### POST /reboot

Restarts the device. Response: `200`, HTML.

### POST /clear-config

Factory reset. The device restarts after about 10 seconds.

| Field | Required | Effect |
|---|---|---|
| `confirm=RESET` | yes | Confirms the reset |
| `keep_wifi=1` | no | Keeps the Wi-Fi name and password. Without it, the device starts in setup mode |
| `keep_display=1` | no | Keeps the panel arrangement and the panel wiring |

```bash
curl -d 'confirm=RESET&keep_wifi=1&keep_display=1' http://<device>/clear-config
```

The reset also erases the device password. The stored board type stays.

| Status | Meaning |
|---|---|
| `200`, HTML | Settings erased |
| `400` | `{"ok": false, "error": "Factory reset requires confirm=RESET"}` |

### POST /hw-test

Shows the test pattern until the next image change.

| Status | Response |
|---|---|
| `200` | `{"ok": true}` |
| `503` | `{"ok": false, "error": "not wired"}` |

### POST /reset-display-pins

Restores the built-in pin map, colour order and driver chip, then restarts.

| Status | Response |
|---|---|
| `200` | `{"ok": true, "rebooting": true}` |
| `503` | `{"ok": false, "error": "not wired"}` |

## Backup

### GET /config-export

Downloads all settings as `spojboard-<device code>-config.json`.

The file contains the Wi-Fi password, the MQTT password and the API keys as plain text. Do not publish
it. It does not contain the device password.

| Status | Meaning |
|---|---|
| `200` | The JSON file |
| `500` | Internal error |
| `503` | Not enough memory |

### POST /config-import

Restores a backup, then restarts after about 2 seconds. The body is the JSON file itself, not a form.

| Query parameter | Effect |
|---|---|
| `geometry=1` | Also restores the panel arrangement |
| `wiring=1` | Also restores pin map, colour order and driver chip. Refused if the file is from another board type |

```bash
curl -H 'Content-Type: application/json' \
     --data-binary @spojboard-A1B2C3-config.json \
     'http://<device>/config-import?geometry=1'
```

```json
{"ok": true, "fields": 41, "boardMismatch": false, "wiringRefused": false,
 "geometryApplied": true, "wiringApplied": false, "fileBoard": "matrixportal_s3"}
```

- A setting that is not in the file keeps its value.
- The device ignores unknown settings.
- If the file is not valid, nothing changes.

| Status | `error` |
|---|---|
| `400` | `Empty request body.` |
| `400` | `That file is not valid JSON, or is truncated or too large.` |
| `400` | `That file is valid JSON but is not a SpojBoard configuration.` |
| `400` | `That backup was written by a newer firmware than this one.` |
| `413` | `Backup file is too large.` (more than 8192 bytes) |
| `500` | Internal error |

## Rest mode

### POST /rest-mode

Switches [rest mode](CONFIGURATION.md#rest-mode) on or off.

```bash
curl -H 'Content-Type: application/json' -d '{"enabled": true}' http://<device>/rest-mode
```

| Status | Meaning |
|---|---|
| `200` | `{"success": true, "restMode": true}` |
| `400` | `enabled` is missing |
| `403` | Not available in setup mode |

## Demo mode

Demo mode shows your own departures. The device does not fetch data during this time.

### GET /demo

Shows the demo page.

### POST /start-demo

Starts demo mode with 1 to 3 departures.

```bash
curl -H 'Content-Type: application/json' http://<device>/start-demo \
     -d '{"departures":[{"line":"22","destination":"Bílá Hora","eta":5,"platform":"A","hasAC":true,"secondEta":12}]}'
```

| Field | Type | Meaning |
|---|---|---|
| `line` | string | Line name |
| `destination` | string | Destination |
| `eta` | integer | Minutes |
| `platform` | string | Platform, or `""` |
| `hasAC` | boolean | Air conditioning |
| `secondEta` | integer | Minutes of the second departure, or `-1` |

This route has no full JSON parser, so send the JSON without spaces between names and values, with
all six fields in this order.

| Status | Meaning |
|---|---|
| `200` | `{"success": true, "message": "Demo mode activated"}` |
| `400` | No departure found in the request |

### POST /stop-demo

Ends demo mode. Response: `302` to `/`.

## Infotext

The infotext is the yellow text that scrolls in the status bar. In Prague it shows the service
alerts from the transit provider.

### GET /infotext

Shows a page to set the text.

### POST /set-infotext

Shows your own text, up to 511 bytes, and hides text from the transit provider until you clear yours.
An empty text also clears it.

```bash
curl -H 'Content-Type: application/json' -d '{"text": "Dinner at 19:00"}' http://<device>/set-infotext
```

| Status | Meaning |
|---|---|
| `200` | `{"success": true}` |
| `400` | `Invalid JSON` or `Missing text field` |

### POST /clear-infotext

Removes your text. Response: `200`, `{"success": true}`.

### GET /current-infotext

```json
{"active": true, "manual": true, "text": "Dinner at 19:00"}
```

`manual` is `true` for your own text and `false` for text from the transit provider.

## Departures

### GET /departures

Shows the departures in memory as a page.

### GET /departures-data

Returns the departures in memory as JSON.

```json
{
  "count": 1,
  "max": 24,
  "deps": [
    {"l": "22", "d": "Bílá Hora", "e": 5, "s": 12, "p": "A", "ac": true, "dl": false, "dm": 0, "sid": "U693Z2P"}
  ]
}
```

| Field | Meaning |
|---|---|
| `count` | Number of departures in the response |
| `max` | Maximum number of departures in memory |
| `l` | Line name |
| `d` | Destination, with the device's short forms (for example `Nádr.`) |
| `e` | Minutes to the departure |
| `s` | Minutes to the next departure of the same line, or `-1` |
| `p` | Platform |
| `ac` | Air conditioning |
| `dl` | `true` if the departure is late |
| `dm` | Delay in minutes |
| `sid` | Stop ID. Empty with MQTT |

## Ticker

### GET /ticker

Shows the ticker page.

### POST /start-ticker

Saves the ticker settings and starts the ticker. The body is a form. The fields are in
[CONFIGURATION.md](CONFIGURATION.md#ticker-page).

- An empty `ticker_api_key` keeps the stored key.
- An empty `ticker_symbol` replaces the stored symbol. To keep the symbol, leave the field out.

| Status | Meaning |
|---|---|
| `200` | `{"success": true, "message": "Ticker mode activated"}` |
| `400` | `API key is required`: no key in the request and no stored key |
| `500` | Internal error |

### POST /stop-ticker

Stops the ticker. Response: `302` to `/`.

### POST /ticker-mode

Switches the ticker on or off with the stored settings.

```bash
curl -H 'Content-Type: application/json' -d '{"enabled": true}' http://<device>/ticker-mode
```

| Status | Meaning |
|---|---|
| `200` | `{"success": true, "tickerMode": true}`. If no API key is stored, the ticker does not start |
| `400` | `enabled` is missing |
| `403` | Not available in setup mode |

## Firmware updates

### GET /update

Shows the upload page.

### POST /update

Installs a `.bin` file (`multipart/form-data`), then restarts after about 10 seconds.

```bash
curl -F firmware=@spojboard-matrixportal_s3-r10-ee6e0341.bin http://<device>/update
```

| Status | Meaning |
|---|---|
| `200`, HTML | Installed. The device restarts |
| `400` | No file in the request. Nothing changes |
| `403` | Not available in setup mode |
| `500` | The installation failed. The page shows the reason |

Send only one file per request, because the device ignores any others.

### GET /check-update

Looks for a new release on GitHub.

```bash
curl http://<device>/check-update
curl -H 'X-Requested-With: curl' http://<device>/check-update
```

The first command returns the last result if it is less than 5 minutes old. The second command always
asks GitHub.

```json
{
  "available": true,
  "releaseNumber": 11,
  "releaseName": "r11",
  "releaseNotes": "...",
  "fileName": "spojboard-matrixportal_s3-r11-0a1b2c3d.bin",
  "fileSize": 1048576,
  "assetUrl": "https://github.com/xbach/spojboard-firmware/releases/download/r11/...",
  "currentDisplay": "2x32",
  "options": [
    {"name": "spojboard-matrixportal_s3-r11-0a1b2c3d.bin", "url": "https://github.com/...", "display": "", "size": 1048576}
  ]
}
```

| Field | Meaning |
|---|---|
| `currentDisplay` | Panel arrangement of the device: `2x32`, `4x32` or `2x64` |
| `options` | All files of the release for this board |
| `options[].display` | Panel arrangement of the file, or empty if the file is for all arrangements |

| Status | Response |
|---|---|
| `200` | Update found, see above |
| `200` | No update: `{"available": false}` |
| `200` | Error: `{"available": false, "error": "..."}`. See [Update errors](TROUBLESHOOTING.md#update-errors) |
| `403` | `{"error": "Updates not available in AP mode"}` |

### POST /download-update

Downloads and installs a file of the latest release, then restarts. Take both values from one entry of
`options` in `/check-update`.

```json
{
  "assetUrl": "https://github.com/xbach/spojboard-firmware/releases/download/...",
  "expectedSize": 1048576
}
```

The device reads the size and the SHA-256 checksum from GitHub and installs the file only if both
match.

| Status | Meaning |
|---|---|
| `200` | `{"success": true, "message": "Rebooting..."}` |
| `400` | A value is missing, or the address is not a SpojBoard release address |
| `403` | Not available in setup mode |
| `409` | The file is not in the latest release for this board. Call `/check-update` again |
| `500` | Download, checksum or installation failed. `error` has the reason |
| `502` | The device could not read the latest release from GitHub. `error` has the reason, see [Check for Updates](TROUBLESHOOTING.md#check-for-updates) |

If an update fails, the device keeps the installed firmware.

## Captive portal routes

These routes exist only in setup mode. They open the settings page on phones and computers. Response:
`302` to `http://192.168.4.1/`.

`/generate_204`, `/gen_204`, `/hotspot-detect.html`, `/library/test/success.html`, `/ncsi.txt`,
`/connecttest.txt`, `/redirect`, `/success.txt`
