# Changelog

All notable changes to SpojBoard firmware will be documented in this file.

## [r11] - Unreleased

### Added
- **Optional device password** on the System tab, off by default. With one set, the web page asks for it before it shows or changes anything, including firmware uploads and backups. You stay signed in on each browser until the password changes
- The page is not encrypted, so the password does not stop someone who records the traffic on your network
- Forgot the password? Start the device while your router is off and join its setup network. The page opens there without a password, and you can change or remove it
- A backup does not contain the device password, and restoring one does not change it. A factory reset erases it
- With a password set, scripts and Home Assistant have to send it too, as HTTP Basic login. In a Home Assistant `rest_command`, add `username` and `password`. See "Device password" in the REST API reference
- **Updates are verified before they are installed.** The device checks GitHub's certificate and compares the download with the SHA-256 checksum GitHub publishes for the release. If either does not match, it keeps the firmware it is running
- An update that cannot be installed now says why, instead of "Download or installation failed"
- After a crash or a power problem, the panel shows the reason for a few seconds at start. The System tab shows it too, with new memory figures
- Each platform symbol can have its own color, chosen next to its direction on the Display tab. The ones you already have stay cyan

### Changed
- Updated the ESP32 platform the firmware is built on (Arduino core 3.3.7 to 3.3.13), with network and web server fixes
- Every internet connection (departures, weather, ticker, updates) checks the server's certificate. On a network that replaces certificates, for example some company networks, they do not load
- Checking for updates needs the current time, so it does not work until the clock is set over NTP. Departures do not depend on this
- The web interface installs only files from the latest SpojBoard release. To install any other build, use the manual upload
- The device accepts changes only from its own page, or from a tool such as curl or Home Assistant, sent to its IP address or its `spojboard-XXXXXX` name. If a script sends commands through a DNS name of your own, a port forward or a proxy, change it to the IP address
- Pages opened through another name, a proxy or a port forward redirect to the device's IP address
- MQTT departures accept numbers and empty values: a line, destination or platform can be a whole number, and `null` counts as a missing field. A departure whose `eta` or `dep` is not a usable number is skipped
- The Display tab does not save line colors that need more than 255 bytes. It asks you to remove a row
- `GET /check-update` called from a script repeats the last result for 5 minutes. The button on the page always asks GitHub

### Fixed
- Saving in setup mode always restarts the device, as the page says. If neither the WiFi network nor its password was entered again, it used to stay in setup mode
- A new row in the line color or platform symbol table shows a ✕ on its delete button, not a cut-off "DEL"
- Scrolling destinations and infotext no longer leave stray pixels when the panel redraws at the same moment
- Saving settings needs much less stack memory, which leaves more room before a crash
- A stop with nothing leaving in the next two hours shows "No Departures" instead of "API Error". When a request does fail, the settings page now gives the reason

## [r10] - 2026-09-02

### Added
- **Panel wiring is now configurable** on a new Hardware tab: RGB channel order, panel driver chip, and an optional custom pin map. A panel whose colours come out wrong — orange looking pink, sky looking teal — is now a setting rather than a custom firmware build
- A **test pattern** button draws three bars labelled R, G and B, so a channel swap takes two seconds to spot instead of guesswork
- A **restore built-in wiring** button that reboots back to the factory pin map. Both it and the Hardware tab work in setup (AP) mode, so a blank panel can always be recovered without a USB cable
- **Configuration backup.** A new Configuration Backup section on the System tab downloads every setting as a JSON file and restores one. Useful before a firmware update, for setting up a second unit without retyping a 300-character API key, and for keeping a copy of a working setup
- A restored file only changes the settings it actually contains, so a backup taken before a firmware update still restores cleanly afterwards. Nothing is written unless the whole file is valid — a truncated or edited-badly file leaves the device exactly as it was
- **Panel arrangement and panel wiring are restored only if you tick the box for them.** They describe the hardware in front of you rather than what is shown on it, so a backup from another unit cannot silently rearrange your display. Panel wiring additionally will not restore across different board types, where the pin numbers do not mean the same thing
- The backup file is plain text you can open and edit, and it **contains your WiFi password and API keys in the clear** — the download button says so. Keep it somewhere private and do not attach it to a bug report
- The **System tab is now available in setup (AP) mode.** Restoring a backup and factory-resetting are what you reach for when a device has dropped into setup mode, so they no longer sit behind the problem they fix. Firmware updates and network status stay hidden there, since neither works without a network

### Changed
- **Panel arrangement is chosen in the settings again**, and now names the panels instead of counting rows: 2x 64x32 chained (128x32), 4x 64x32 in a 2x2 grid (128x64), or 2x 64x64 chained (128x64). Both 128x64 options are the same pixel size but different hardware, so the list says which panels each one means
- A **single 128x64 module** is supported by the 2x 64x64 setting — the two are identical as far as the display driver is concerned, so no separate firmware is needed
- Existing settings carry over: a display set to 128x32 stays 128x32, and one set to 128x64 becomes the 4-panel grid, which is what that option has always meant
- **A reset can now keep your WiFi credentials, your panel setup, or both.** Two tick-boxes beside the reset field: keep WiFi and the device rejoins your network on the same address instead of starting a hotspot, so you carry on configuring it from the same browser tab; keep the panel arrangement and wiring and the display comes back looking the same instead of needing to be described again. Both start unticked, so a plain reset is still a full factory reset
- **Factory reset now asks you to type RESET** rather than clicking through two pop-ups, and the device itself requires that word — so a stray click or a script cannot wipe a device. Its warning now also says that panel arrangement and wiring are erased too, which on 64px panels or custom wiring means the display comes back wrong until you set it again on the Hardware tab
- The **panel arrangement setting moved to the Hardware tab**, next to the wiring. Both describe the panels you attached rather than what is drawn on them, and both only take effect at boot, so changing them together now costs one restart instead of two. It is also reachable during setup (AP) mode, where the Display tab is not shown

### Fixed
- The sleep button now works during a **scheduled** rest. It was dead in exactly the case you would reach for it: the panel dark on a schedule, the button drawn as if rest were off, and pressing it doing nothing at all
- A manual sleep or wake no longer switches the schedule off for good. Previously one press meant the rest schedule never ran again until you pressed it a second time; now a manual choice holds until the schedule next changes its mind, and then the schedule takes over again
- Waking the panel by any route resumes departure and ticker fetching, not just the backlight
- A saved rest schedule applies immediately instead of waiting up to half an hour for the next check
- Saving from the setup (AP) portal no longer silently switches off settings it never showed you. Platform symbols, destination scrolling, dual departure times, debug logging and weather were all turned off by any save made during setup, because the form reported sending every tab while only showing two
- Saving a wiring change now actually restarts the device. It used to save the setting, announce a restart, and not perform one — so the new channel order or pin map sat unapplied until the next power cycle
- The restart screen names the reason it is restarting. Anything that was not a transit-provider change previously claimed "WiFi Network Changed" and showed an SSID nobody had touched
- **Weather refresh now accepts the range the form offers.** The field advertises 5 to 120 minutes, but saving silently forced anything outside 10 to 60 back into that narrower band — type 90, get 60; type 5, get 10, with no message either way. Every value the form allows is now kept
- A factory reset no longer forgets which board it is. The stored board type was erased along with everything else, so the next boot re-recorded whatever firmware happened to be flashed — quietly disarming the check that stops the wrong firmware running on a board

## [r9] - 2026-08-22

### Fixed
- Weather now shows rain, not snow, during rain showers
- Long text is measured correctly again, fixing scroll positions that could jump a line
- A display that fails to start no longer stops WiFi, the web interface and updates from working, so a board with a panel fault stays reachable
- Update checks no longer fail on releases that offer several downloads

### Added
- Choose which panel layout to install when a release offers more than one, preselected to match the current setting
- Desktop test suite covering firmware-file naming and update parsing

### Changed
- The board now appears on your network as `spojboard-9B9D2C` instead of `esp32s3-9B9D2C`, so it is recognisable in a router's device list; the name is shown on the System tab and matches the setup network name the board creates
- Firmware build IDs are now the git commit they were built from, so a board reports exactly which source it runs; builds from uncommitted changes are labelled `-dirty`
- Exact toolchain and library versions are pinned, so a given release always rebuilds to the same firmware
- Removed telnet logging; the debug-mode setting now controls detailed logging on the serial console

## [r8] - 2026-06-24

### Added
- Progressive multi-stop display: departures paint as each stop responds, instead of waiting for the slowest stop
- Fetch more departures per stop (Prague) for better "next departure" (secondary ETA) coverage

### Changed
- Secondary ETA now matches only departures from the same stop
- Lower memory use (lazy MQTT buffers + per-stop refactor), freeing internal RAM on 4-panel displays
- Minor DepartureMono font glyph adjustments

### Fixed
- Remove duplicate departure rows (which also made the secondary ETA mirror the main one)
- Work with older Golemio API keys that include an email address (#5)
- Keep the last good weather reading during a brief network hiccup instead of blanking it, and retry failed fetches sooner
- A stop that fails to refresh now keeps its last-known departures instead of going blank
- Parse Berlin (BVG) departures reliably at busy hubs

## [r7] - 2026-06-23


### Changed
- Shorten the datetime delay before the first infotext scroll-in for a snappier status bar

### Fixed
- Parse large BVG responses correctly and raise HTTP timeouts to 15s to prevent dropped fetches
- Resolve 4-panel (128x64) bootloop by dropping the PSRAM workaround
- Brighten the secondary ETA gray on the 4-panel 5-bit display for better legibility
- Handle quotes and control characters safely in infotext JSON
- Center the status message above the status bar

## [r6] - 2026-05-12

### Added
- Infotext scrolling in status bar with datetime alternation, including Golemio service alerts and a manual override test page
- Candlestick chart ticker mode via Twelve Data API (stocks and crypto)
- 128x64 display support with VirtualMatrixPanel, web UI display size selector, and dynamic numDepartures max
- Configurable line color defaults with `?` optional positional wildcard
- Absolute departure time display (HH:MM) for distant departures beyond 60 minutes
- Claude-powered changelog generation tooling for releases

### Changed
- Refactored display rendering to use DisplayLayout struct, replacing hardcoded row, width, Y-axis, and status bar magic numbers
- Hide non-connection tabs and action buttons while in AP mode
- Adjusted medium/condensed font selection thresholds

### Fixed
- 4-panel memory issues and config save crash on 128x64 builds
- DST transitions now use a POSIX TZ string for correct CET/CEST handover
- Buffer safety hardened, data race resolved, and heap fragmentation reduced
- Destination overflow when dual ETA is enabled alongside a single-ETA row
- Zero-pad hour in absolute departure time
- Scrolling destination clear bounds corrected

## [r5] - 2026-02-09

### Added
- Dual ETA display showing next departure for same line+destination
- Platform-to-arrow directional symbols (configurable per platform/stop ID)
- Multi-hardware variant support (MatrixPortal S3 + generic ESP32-S3 N8R2)
- Manual rest mode toggle via web UI
- Departures debug list in web config
- "Loading Departures..." screen on boot and rest mode exit (replaces misleading "No Departures")
- Help text for line color wildcard pattern syntax
- Rest mode period input validation (HH:MM-HH:MM format)

### Changed
- Redesigned web configuration interface with tabbed layout
- Per-tab config save (only sends active tab fields)
- Full day names and numeric dates in status bar
- Display rendering moved to CPU core 1 for smoother updates
- Display state machine centralized in DisplayController
- Departure sort: secondary sort by destination (was line name)
- Cold temperature color changed from blue to cyan

### Fixed
- Line color config lost on save (stale JS serialization overwrote with wrong selectors)
- Timezone parsing issues for some departures
- XSS vulnerabilities, thread safety, HTTP limits, config validation
- Rest mode display clearing via signalDisplayUpdate
- Font descender artifacts removed

## [r4] - 2026-01-20

### Added
- Weather display with Open-Meteo API integration (icon and temperature on status bar)
- Rest mode for scheduled display power saving with REST API control endpoint
- MQTT integration for self-hosted transit data (see `docs/MQTT.md`)
- Configurable destination scrolling option for long names (default: off)
- Code formatting config (clang-format and editorconfig)

### Performance
- Chunked HTTP reading for Prague and Berlin APIs (reduced memory usage)

### Fixed
- Line number preformatting for consistent display alignment

## [r3] - 2026-01-10

### Added
- **Demo Mode**: Standalone demo mode with customizable sample departures
  - Web interface to edit sample departures (line, destination, ETA, A/C status)
  - Available in both AP and STA modes
- **Smart ETA Updates**: 10-second ETA recalculation from cached timestamps
  - Reduces API calls by 6x while keeping display fresh
  - Allows longer refresh intervals (up to 300s)
- **Telnet Logging**: Remote debugging via telnet (port 23)
  - Enable via debugMode config field in settings
- **Extended Departure Buffer**: Increased from 6 to 12 departures
  - Provides 8-12 minute buffer during peak times
- **Condensed Font Support**: Automatic font switching for long destinations
  - DepartureMonoCondensed5pt8b for destinations >16 chars (23 char capacity)
- **API Retry Logic**: Improved error handling and user feedback
- **Factory Reset**: Reset to defaults via settings page
- **Custom Line Colors**: User-configurable color mapping system
  - Pattern matching with trailing asterisk (e.g., "9*=CYAN")

### Changed
- **API Optimization**: Always fetch MAX_DEPARTURES (12) per stop for optimal caching
  - Increased JSON buffer to 12KB for busy stops
- **Web UI Improvements**
- **Display Improvements**
- **Logging**: All Serial.println() converted to debugPrintln() for consistent logging

### Fixed
- **OTA Handler**: Split handleUpdateUpload into separate progress/complete handlers
- **Stack Overflow**: Made tempDepartures static (~2KB moved off stack)
- **API Query**: minDepartureTime now queried in API, removed unnecessary filtering in parser
- **Font Metrics**: Fixed xAdvance values in DepartureMono5pt8b

## [r2] - 2026-01-09

### Fixed
- Enable HTTP redirect following for GitHub asset downloads

## [r1] - Initial Release

Initial public release of SpojBoard firmware.
