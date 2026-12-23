# Architecture

This page explains how the firmware is built: tasks, shared data, data flow and memory. All paths
start at `src/`.

## Folders

| Folder | Content |
|---|---|
| `main.cpp` | `setup()` and `loop()` |
| `core/` | Shared state, tasks and the connection between the other folders |
| `api/` | Clients for Golemio, BVG, MQTT, weather and ticker |
| `config/` | Settings, storage, backup, panel arrangements, pin maps |
| `display/` | What to show (`DisplayController`) and how to draw it (`DisplayManager`) |
| `network/` | Wi-Fi, web server, web pages, firmware updates |
| `utils/` | Time, HTTP, log, rest mode, restart reasons, text conversion |
| `fonts/` | Links to the [fonts](FONTS.md) in the submodule |

| Module in `core/` | Content |
|---|---|
| `AppState` | Shared data and all mutexes |
| `AppCallbacks` | Functions that the web server and the API clients call |
| `DisplayBridge` | `signalDisplayUpdate()` and `displayRenderTask()` |
| `TransitOrchestrator` | `apiFetchTask()`, list of departures, `recalculateETAs()` |
| `AppRuntime` | Parts of `loop()`: Wi-Fi check, rest mode schedule, timers |

## Tasks

| Task | Core | Priority | Stack | Work |
|---|---|---|---|---|
| Wi-Fi and TCP/IP (from the ESP32 platform) | 0 | - | - | Network |
| `displayRenderTask` | 1 | 2 | 12288 bytes | Updates the display after a notification |
| `apiFetchTask` | 1 | 1 | 16384 bytes | Fetches departures, weather and ticker data |
| `loop()` | 1 | 1 | - | Web server, Wi-Fi check, minutes, rest mode schedule |

HTTP requests to the internet run in `apiFetchTask`, so the settings page and the display work
during a request. Only `/check-update` and `/download-update` run in `loop()`, so the settings page
waits for them.

## Mutexes

`createMutexes()` in `core/AppState.cpp` creates all mutexes.

| Mutex | Protects |
|---|---|
| `signalMutex` | `signalDisplayUpdate()`, which more than one task calls |
| `apiDataMutex` | Departures, weather, service alerts (infotext), ticker data, stop name, error state |
| `displayMutex` | The copy of the data for the render task |
| `displayHwMutex` | Drawing to the display, with the exceptions below |
| `configMutex` | The settings, while they are saved or copied |

Rules:

1. Take the mutexes in this order: `signalMutex`, `apiDataMutex`, `displayMutex`.
2. While you hold `displayHwMutex` or `configMutex`, do not take another mutex.
3. Do not hold a mutex during a network request. Copy the data first, then release the mutex.
4. If you add code that draws, draw from a callback in `core/AppCallbacks.cpp` and take
   `displayHwMutex` there. `onHwTestPattern()` is an example.

Some code draws without `displayHwMutex`:

| Drawing | Code |
|---|---|
| Progress of an update | `otaProgressCallback()` and `githubOtaProgressCallback()` in `network/ConfigWebServer.cpp` |
| First image of demo mode | `handleStartDemo()` in `network/ConfigWebServer.cpp` |
| Wi-Fi status at startup | `setup()` in `main.cpp` |
| Scrolling destinations and infotext | `serviceDisplayTicks()` in `core/AppRuntime.cpp` |

## From request to display

1. `apiFetchTask()` copies the settings and starts a cycle when the refresh interval has passed.
2. It calls `fetchStop()` once per stop, with a pause of 1 second between two stops. MQTT has one
   request for all departures.
3. It puts the departures of all stops into one list and sorts them by time. If a stop cannot be
   read, the old departures of that stop stay in the list.
4. `publishDepartureSnapshot()` removes departures below the minimum departure time and keeps the
   first 24. It adds the second time of each line and copies the result to `departures[]`.
5. `signalDisplayUpdate()` copies the data for the render task and notifies it.
6. `displayRenderTask()` calls `DisplayController::render()`, which selects the screen.
   `DisplayManager` draws it.

After startup, the display gets new data after each stop. Later, it gets new data once per cycle.

Every 10 seconds, `recalculateETAs()` recalculates the minutes from the stored departure times and
removes past departures. It needs no request.

If one or more stops could not be read, the next cycle starts after 15 seconds. All limits are in
[CONFIGURATION.md](CONFIGURATION.md#fixed-limits).

### Second departure time

If **Show multiple departure times** is on, `attachSecondETAs()` looks for the next departure of each
row. Line, destination and stop must be the same. The row shows both times.

`drawDepartures()` then hides each later row with the same line and destination, but it does not
compare the stop. If two stops have the same line and destination, only the earliest row is visible.

## Screens

`DisplayController` shows the first screen in this list whose condition is true:

| Order | Condition | Screen |
|---|---|---|
| 1 | Demo mode | Demo departures |
| 2 | Rest mode | Dark display |
| 3 | Ticker | Price chart |
| 4 | Setup mode | Name and password of the setup network |
| 5 | No Wi-Fi connection | `WiFi Connecting...` |
| 6 | A required setting is empty | `Setup Required` and the address |
| 7 | Error, and no departures in memory | `API Error` and `Fix at:` with the address |
| 8 | No departures | `Loading Departures...` or `No Departures` |
| 9 | All other cases | Departures |

### Colours and text

| Element | Rule |
|---|---|
| Minutes | Red below 2, yellow from 2 to 4, white from 5, orange if the departure is late |
| Less than 1 minute | `<1'` |
| More than 60 minutes | Clock time instead of minutes, white |
| Second time | Grey |
| Cyan asterisk before the destination | Air conditioning |
| Temperature | Cyan below 8, white from 8 to 16, yellow from 17 to 25, red above 25 |

`shortenDestination()` in `api/DepartureData.cpp` shortens frequent words:

| Original | Short form |
|---|---|
| `Nádraží`, `nádraží` | `Nádr.`, `nádr.` |
| `Sídliště` | `Sídl.` |
| `Nemocnice` | `Nem.` |
| `S+U Hauptbahnhof` | `Hauptbahnhof` |
| `Hauptbahnhof` after another word | `Hbf` |
| `Bahnhof` | `Bhf` |
| `(Berlin)` | `(B)` |
| `Richtung` between two words | `->` |

## Wi-Fi states

| State | When | Behaviour |
|---|---|---|
| Normal mode | Connected to your Wi-Fi | All functions |
| Setup mode | No connection after 20 attempts, 500 ms each, at startup | Own network `SpojBoard-<4 characters>`, new random password at each startup, address `192.168.4.1`. No departures, no updates |

If the connection stops later, the device stays in normal mode and tries to connect again.

## Memory

| Buffer | Size |
|---|---|
| `departures[]` | 24 departures |
| List of all stops | 144 departures |
| JSON document, Golemio | 12 KB |
| Response text, BVG | up to 32 KB, then an 8 KB JSON document |
| JSON document, weather | 4 KB |
| JSON document, ticker | 8 KB |
| MQTT: client buffer, message text, JSON document | 8 KB each |
| MQTT: list of departures | 144 departures |

The MQTT buffers are allocated only when MQTT is used. The firmware does not use PSRAM. A 128x64 image
uses 5 bits per colour instead of 8 to save RAM.

HTTPS needs a large free block of memory. If you add a feature, compare the `MEM@` lines before and
after, see [Memory lines](TROUBLESHOOTING.md#memory-lines).

## Network connections

All HTTPS requests use `SecureApiClient` in `utils/HttpUtils`, which checks the certificate of the
server. The update functions also check its validity dates, so they need the right time.

A download from GitHub is installed only if all of these are true:

- the file belongs to the latest release for this board
- the download address starts with the release address of this repository
- the size and the SHA-256 checksum are the same as on GitHub

A manual upload has none of these checks.

## Settings

`config/AppConfig` loads and stores the settings in the `nvs` partition. `configClamp()` in
`config/ConfigJson.cpp` limits most numbers. It runs at startup, after a save and after a restore.

The settings page has two more checks in `network/ConfigWebServer.cpp`:

- `parseOptionalSettings()` limits latitude and longitude.
- `parseHardwareSettings()` ignores values outside the range for arrangement, colour order, driver
  chip and pins.

## Modules with host tests

These modules do not use Arduino code. `pio test -e native` tests them on your computer.

| Folder | Modules |
|---|---|
| `config/` | `ConfigJson`, `HardwareProfile`, `PanelGeometry` |
| `network/` | `OtaAssetName`, `OtaAssetSelect`, `OtaVerify`, `RequestGuard`, `TabDispatch`, `UpdateRequest`, `WebAuth` |
| `utils/` | `ResetReason`, `RestPolicy` |

If you change one of these modules, change its test in `test/` too.
