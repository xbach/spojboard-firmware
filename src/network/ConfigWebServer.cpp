#include "ConfigWebServer.h"
#include "TabDispatch.h"
#include "UpdateRequest.h"
#include "WiFiManager.h"      // getDeviceCode() for the export filename
#include "../config/ConfigJson.h" // config <-> JSON backup/restore (TA-0307)
#include "../core/AppState.h" // departures[]/departureCount/apiDataMutex (shared state)
#include "../utils/Logger.h"
#include "../utils/ResetReason.h"
#include "../display/DisplayManager.h"
#include "../api/WeatherAPI.h"
#include "web/WebTemplates.h"
#include "web/DashboardPage.h"
#include "web/LoginPage.h"
#include "web/DemoPage.h"
#include "web/InfoTextPage.h"
#include "web/TickerPage.h"
#include "web/DeparturesPage.h"
#include "web/UpdatePage.h"
#include "web/ApiHandlers.h"
#include "web/WebUtils.h"
#include <WiFi.h>
#include <esp_random.h>
#include <Update.h>
#include <ArduinoJson.h>
#include <string.h>

static_assert(sizeof(Config::webPassword) == WEB_PASSWORD_MAX + 1, "webPassword must fit WEB_PASSWORD_MAX");
static_assert(sizeof(Config::webToken) == SESSION_TOKEN_LEN + 1, "webToken must fit a session token");

namespace
{
class DeviceWebServer : public WebServer
{
  public:
    using WebServer::WebServer;

    // Each request starts without form fields. The core does this too since 3.3.12.
    void dropUnfinishedForm()
    {
        delete[] _postArgs;
        _postArgs = nullptr;
        _postArgsLen = 0;
    }
};

// Chrome keeps no cookie longer than 400 days. Each visit of the dashboard
// renews it.
constexpr long SESSION_COOKIE_MAX_AGE = 34560000L;

void newSessionToken(char out[SESSION_TOKEN_LEN + 1])
{
    uint8_t random[SESSION_TOKEN_BYTES];
    esp_fill_random(random, sizeof(random));
    formatSessionToken(random, out);
}

// Working copy of the settings for a handler that changes them. STATIC, not a
// local: Config is about 2.5 KB and the loop task has an 8 KB stack. One buffer
// serves every handler, because each extra one costs heap that the HTTPS requests
// need. Safe only in loop context, where one handler runs at a time: do not call
// it from another task, or from code that a handler with a copy in use calls.
Config& workingCopy(const Config& current)
{
    static Config copy;
    copy = current;
    return copy;
}
} // namespace

// Static instance pointer for OTA callback
ConfigWebServer *ConfigWebServer::instanceForCallback = nullptr;

ConfigWebServer::ConfigWebServer()
    : server(nullptr), otaManager(nullptr), githubOTA(nullptr), displayManager(nullptr),
      currentConfig(nullptr),
      wifiConnected(false), apModeActive(false),
      apSSID(""), apPassword(""), apClientCount(0),
      apiError(false), apiErrorMsg(""), departureCount(0), stopName(""),
      demoModeActive(false), restModeActive(false), restModeManual(false), tickerModeActive(false),
      onSaveCallback(nullptr), onRefreshCallback(nullptr), onRebootCallback(nullptr),
      onDemoStartCallback(nullptr), onDemoStopCallback(nullptr), onRestModeCallback(nullptr),
      onHwTestCallback(nullptr),
      onTickerStartCallback(nullptr), onTickerStopCallback(nullptr), onTickerModeCallback(nullptr),
      uploadAdmitted(false)
{
    otaManager = new OTAUpdateManager();
    githubOTA = new GitHubOTA();
    instanceForCallback = this;
}

ConfigWebServer::~ConfigWebServer()
{
    stop();

    if (otaManager != nullptr)
    {
        delete otaManager;
        otaManager = nullptr;
    }

    if (githubOTA != nullptr)
    {
        delete githubOTA;
        githubOTA = nullptr;
    }
}

bool ConfigWebServer::begin()
{
    if (server != nullptr)
    {
        return true; // Already started
    }

    server = new DeviceWebServer(80);

    // One gate in front of every route, including any added later. The upload
    // chunk handler is the exception: it runs while the request is still being
    // parsed, before this, so handleUpdateProgress() checks for itself.
    // Host is collected although WebServer has hostHeader(): that one keeps the
    // previous request's value when a request sends none.
    static const char* guardedHeaders[] = {"Host", "Origin", "Content-Type", "X-Requested-With", "Accept", "Cookie"};
    server->collectHeaders(guardedHeaders, sizeof(guardedHeaders) / sizeof(guardedHeaders[0]));
    server->addMiddleware([this](WebServer&, Middleware::Callback next)
                          { return admitRequest() ? next() : true; });

    // Register handlers with lambda wrappers to access 'this'
    server->on("/", HTTP_GET, [this]()
               { handleRoot(); });
    server->on(LOGIN_PATH, HTTP_GET, [this]()
               { handleLogin(); });
    server->on(LOGIN_PATH, HTTP_POST, [this]()
               { handleLoginPost(); });
    server->on("/save", HTTP_POST, [this]()
               { handleSave(); });
    server->on("/refresh", HTTP_POST, [this]()
               { handleRefresh(); });
    server->on("/reboot", HTTP_POST, [this]()
               { handleReboot(); });
    // Panel wiring aids (TA-0302). Both available in AP mode: a panel blanked by
    // a bad map is a plausible reason the user is there.
    server->on("/hw-test", HTTP_POST, [this]()
               { handleHwTest(); });
    server->on("/reset-display-pins", HTTP_POST, [this]()
               { handleResetDisplayPins(); });
    server->on("/clear-config", HTTP_POST, [this]()
               { handleClearConfig(); });
    // Config backup (TA-0307). Both available in AP mode, for the same reason
    // the Hardware tab is: these are the tools that get a broken device back,
    // and AP mode is where a broken device ends up.
    server->on("/config-export", HTTP_GET, [this]()
               { handleConfigExport(); });
    server->on("/config-import", HTTP_POST, [this]()
               { handleConfigImport(); });
    server->on("/update", HTTP_GET, [this]()
               { handleUpdate(); });
    server->on("/update", HTTP_POST,
               [this]() { handleUpdateComplete(); },  // Completion handler
               [this]() { handleUpdateProgress(); }   // Upload chunk handler
    );
    server->on("/check-update", HTTP_GET, [this]()
               { handleCheckUpdate(); });
    server->on("/download-update", HTTP_POST, [this]()
               { handleDownloadUpdate(); });
    server->on("/demo", HTTP_GET, [this]()
               { handleDemo(); });
    server->on("/start-demo", HTTP_POST, [this]()
               { handleStartDemo(); });
    server->on("/stop-demo", HTTP_POST, [this]()
               { handleStopDemo(); });
    server->on("/rest-mode", HTTP_POST, [this]()
               { handleRestMode(); });
    server->on("/ticker", HTTP_GET, [this]()
               { handleTicker(); });
    server->on("/start-ticker", HTTP_POST, [this]()
               { handleStartTicker(); });
    server->on("/stop-ticker", HTTP_POST, [this]()
               { handleStopTicker(); });
    server->on("/ticker-mode", HTTP_POST, [this]()
               { handleTickerMode(); });
    server->on("/departures", HTTP_GET, [this]()
               { handleDepartures(); });
    server->on("/departures-data", HTTP_GET, [this]()
               { handleDeparturesData(); });
    server->on("/infotext", HTTP_GET, [this]()
               { handleInfoText(); });
    server->on("/set-infotext", HTTP_POST, [this]()
               { handleSetInfoText(); });
    server->on("/clear-infotext", HTTP_POST, [this]()
               { handleClearInfoText(); });
    server->on("/current-infotext", HTTP_GET, [this]()
               { handleCurrentInfoText(); });
    server->onNotFound([this]()
                       { handleNotFound(); });

    server->begin();

    // Initialize OTA manager
    if (otaManager != nullptr)
    {
        otaManager->begin();
    }

    logTimestamp();
    Serial.println("Web server started on port 80");

    return true;
}

void ConfigWebServer::stop()
{
    if (server != nullptr)
    {
        server->stop();
        delete server;
        server = nullptr;

        logTimestamp();
        Serial.println("Web server stopped");
    }
}

void ConfigWebServer::handleClient()
{
    if (server != nullptr)
    {
        // The server parses and answers a request within one call.
        if (otaManager != nullptr)
        {
            otaManager->beginRequest();
        }
        uploadAdmitted = false;
        basicLogin = BasicLogin::Unchecked;
        static_cast<DeviceWebServer*>(server)->dropUnfinishedForm();
        server->handleClient();
    }
}

void ConfigWebServer::setCallbacks(ConfigSaveCallback onSave, RefreshCallback onRefresh, RebootCallback onReboot,
                                  DemoStartCallback onDemoStart, DemoStopCallback onDemoStop,
                                  RestModeCallback onRestMode,
                                  TickerStartCallback onTickerStart, TickerStopCallback onTickerStop,
                                  TickerModeCallback onTickerMode,
                                  HwTestCallback onHwTest)
{
    onSaveCallback = onSave;
    onRefreshCallback = onRefresh;
    onRebootCallback = onReboot;
    onDemoStartCallback = onDemoStart;
    onDemoStopCallback = onDemoStop;
    onRestModeCallback = onRestMode;
    onHwTestCallback = onHwTest;
    onTickerStartCallback = onTickerStart;
    onTickerStopCallback = onTickerStop;
    onTickerModeCallback = onTickerMode;
}

void ConfigWebServer::setDisplayManager(DisplayManager *displayMgr)
{
    displayManager = displayMgr;
}

void ConfigWebServer::updateState(const Config *config,
                                  bool connected, bool apMode,
                                  const char *ssid, const char *password, int clientCount,
                                  bool error, const char *errorMsg,
                                  int depCount, const char *stop,
                                  bool demoMode, bool restMode, bool restManual,
                                  bool tickerMode)
{
    currentConfig = config;
    wifiConnected = connected;
    apModeActive = apMode;
    apSSID = ssid;
    apPassword = password;
    apClientCount = clientCount;
    apiError = error;
    apiErrorMsg = errorMsg;
    departureCount = depCount;
    stopName = stop;
    demoModeActive = demoMode;
    restModeActive = restMode;
    restModeManual = restManual;
    tickerModeActive = tickerMode;
}

GuardVerdict ConfigWebServer::checkRequest()
{
    String host = server->header("Host");
    String origin = server->header("Origin");
    host.trim();
    origin.trim();

    const HTTPMethod method = server->method();
    return guardRequest(method == HTTP_GET || method == HTTP_HEAD, host.c_str(), origin.c_str(),
                        server->client().localIP().toString().c_str(), WiFiManager::getHostname());
}

AccessVerdict ConfigWebServer::checkSession(const char* path)
{
    const AccessVerdict verdict =
        checkAccess(apModeActive, currentConfig ? currentConfig->webPassword : nullptr,
                    currentConfig ? currentConfig->webToken : nullptr, path, server->header("Accept").c_str(),
                    server->header("Cookie").c_str());
    const bool needsLogin = verdict == AccessVerdict::ShowLogin || verdict == AccessVerdict::Unauthorized;
    return needsLogin && hasBasicLogin() ? AccessVerdict::Allow : verdict;
}

bool ConfigWebServer::hasBasicLogin()
{
    if (basicLogin == BasicLogin::Unchecked)
    {
        basicLogin = BasicLogin::Refused;
        char attempt[WEB_PASSWORD_MAX + 1];
        // Shares the limit with the sign-in page, or guessing would move here.
        if (extractBasicPassword(server->header("Authorization").c_str(), attempt, sizeof(attempt)) &&
            loginThrottle.waitSeconds(millis()) == 0)
        {
            if (passwordMatches(attempt, currentConfig->webPassword))
            {
                basicLogin = BasicLogin::Accepted;
            }
            else
            {
                loginThrottle.failed(millis());
                logTimestamp();
                Serial.println("Web: Basic login refused, wrong password");
            }
        }
    }
    return basicLogin == BasicLogin::Accepted;
}

AccessVerdict ConfigWebServer::checkSession()
{
    return checkSession(server->uri().c_str());
}

void ConfigWebServer::sendSessionCookie(const char* token)
{
    char cookie[128];
    snprintf(cookie, sizeof(cookie), SESSION_COOKIE_NAME "=%s; Max-Age=%ld; Path=/; HttpOnly; SameSite=Lax", token,
             *token ? SESSION_COOKIE_MAX_AGE : 0L);
    server->sendHeader("Set-Cookie", cookie);
}

bool ConfigWebServer::admitRequest()
{
    const GuardVerdict verdict = checkRequest();
    if (verdict == GuardVerdict::Allow)
    {
        switch (checkSession())
        {
        case AccessVerdict::Allow:
            return true;
        case AccessVerdict::ShowLogin:
            server->sendHeader("Location", LOGIN_PATH);
            server->send(302, "text/plain", "");
            return false;
        case AccessVerdict::NotReady:
            server->send(503, "application/json",
                         "{\"ok\":false,\"success\":false,\"error\":\"Starting up, try again.\"}");
            return false;
        case AccessVerdict::Unauthorized:
            break;
        }
        server->send(401, "application/json",
                     "{\"ok\":false,\"success\":false,\"error\":\"Sign in with the device password first.\"}");
        return false;
    }

    const String address = "http://" + server->client().localIP().toString();
    if (verdict == GuardVerdict::RedirectToDevice)
    {
        // Keep the path, so a script reading /departures-data under a custom DNS
        // name still gets there. Setup mode always starts at the front page.
        const String path = server->uri();
        server->sendHeader("Location", address + (apModeActive || !path.startsWith("/") ? String("/") : path));
        server->send(302, "text/plain", "");
        return false;
    }

    logTimestamp();
    Serial.print("Web: refused request to ");
    Serial.println(server->uri());
    server->send(403, "application/json",
                 "{\"ok\":false,\"success\":false,\"error\":\"Request refused. Open the device at " + address +
                     "/ and try again.\"}");
    return false;
}

void ConfigWebServer::handleLogin()
{
    // Nothing to sign in to, or signed in already.
    if (checkSession("/") == AccessVerdict::Allow)
    {
        server->sendHeader("Location", "/");
        server->send(302, "text/plain", "");
        return;
    }
    server->send(200, "text/html", buildLoginPage(""));
}

void ConfigWebServer::handleLoginPost()
{
    if (checkSession("/") == AccessVerdict::Allow)
    {
        server->sendHeader("Location", "/");
        server->send(302, "text/plain", "");
        return;
    }

    const uint32_t wait = loginThrottle.waitSeconds(millis());
    if (wait > 0)
    {
        server->sendHeader("Retry-After", String(wait));
        server->send(429, "text/html",
                     buildLoginPage("Too many wrong passwords. Try again in " + String(wait) + " seconds."));
        return;
    }

    if (!passwordMatches(server->arg("pw").c_str(), currentConfig->webPassword))
    {
        loginThrottle.failed(millis());
        logTimestamp();
        Serial.println("Web: sign-in refused, wrong password");
        server->send(401, "text/html", buildLoginPage("Wrong password"));
        return;
    }

    loginThrottle.succeeded();
    if (!isSessionToken(currentConfig->webToken))
    {
        // A password without a token: that write to flash was lost. Without a new
        // token the right password would never get in.
        Config& newConfig = workingCopy(*currentConfig);
        newSessionToken(newConfig.webToken);
        onSaveCallback(newConfig, false, "connection");
    }
    sendSessionCookie(currentConfig->webToken);
    server->sendHeader("Location", "/");
    server->send(302, "text/plain", "");
}

void ConfigWebServer::handleRoot()
{
    if (currentConfig == nullptr)
    {
        server->send(500, "text/plain", "Server not initialized");
        return;
    }

    if (!apModeActive && currentConfig->webPassword[0] != '\0')
    {
        sendSessionCookie(currentConfig->webToken);
    }

    SystemHealth health = {resetReasonText(currentResetReason()), ESP.getMinFreeHeap(), 0, 0};
    if (apiFetchTaskHandle != NULL)
    {
        health.fetchStackTotal = API_FETCH_STACK_BYTES;
        health.fetchStackPeak = API_FETCH_STACK_BYTES - uxTaskGetStackHighWaterMark(apiFetchTaskHandle);
    }

    sendDashboardPage(
        server,
        currentConfig,
        apModeActive,
        wifiConnected,
        apSSID,
        apClientCount,
        apiError,
        apiErrorMsg,
        departureCount,
        stopName,
        demoModeActive,
        restModeActive,
        restModeManual,
        health
    );
}

void ConfigWebServer::handleSave()
{
    if (currentConfig == nullptr || onSaveCallback == nullptr)
    {
        server->send(500, "text/plain", "Server not initialized");
        return;
    }

    // Create a copy of config to modify
    Config& newConfig = workingCopy(*currentConfig);
    bool wifiChanged = false;
    bool cityChanged = false;
    bool displaySizeChanged = false;

    // Determine which tab is being saved (default "all" for AP mode / backward compat)
    String tab = server->hasArg("tab") ? server->arg("tab") : "all";

    // Validate stop count before parsing (only when transit tab is being saved)
    if (tabSubmitted(tab.c_str(), "transit", apModeActive))
    {
        if (server->hasArg("prague_stops"))
        {
            String stops = server->arg("prague_stops");
            int numStops = countStops(stops.c_str());
            if (numStops > 12)
            {
                server->send(400, "text/plain",
                    "Error: Too many stops configured (max 12). Please reduce the number of stops.\n"
                    "With 1-second delay between API calls, 12 stops takes 12+ seconds to query.");
                logTimestamp();
                debugPrintln("Config save failed: too many Prague stops");
                return;
            }
        }
        if (server->hasArg("berlin_stops"))
        {
            String stops = server->arg("berlin_stops");
            int numStops = countStops(stops.c_str());
            if (numStops > 12)
            {
                server->send(400, "text/plain",
                    "Error: Too many stops configured (max 12). Please reduce the number of stops.\n"
                    "With 1-second delay between API calls, 12 stops takes 12+ seconds to query.");
                logTimestamp();
                debugPrintln("Config save failed: too many Berlin stops");
                return;
            }
        }
    }

    // Parse configuration using tab-specific dispatch.
    // Only parse fields belonging to a tab that was actually SUBMITTED, to avoid:
    // 1. Wasting heap parsing fields that weren't sent
    // 2. Resetting checkboxes (absent = false) from tabs that were never rendered
    //
    // (2) is not hypothetical: AP mode renders connection + hardware only and posts
    // no `tab`, so it arrives as "all". Running every parser then cleared
    // showPlatform, scrollEnabled, showMultipleTimes, debugMode and weatherEnabled
    // on every setup save. tabSubmitted() is where that rule lives now, and it
    // mirrors DashboardPage's rendering condition on purpose.
    if (tabSubmitted(tab.c_str(), "system", apModeActive))
    {
        const String typed = server->arg("web_password");
        const String confirm = server->arg("web_password_confirm");
        const char* problem = nullptr;
        const PasswordChange change =
            passwordChange(server->hasArg("web_password_remove"), typed.c_str(),
                           server->hasArg("web_password_confirm") ? confirm.c_str() : nullptr, &problem);
        if (change == PasswordChange::Invalid)
        {
            server->send(400, "text/plain", problem);
            return;
        }
        if (change == PasswordChange::Set)
        {
            strlcpy(newConfig.webPassword, typed.c_str(), sizeof(newConfig.webPassword));
            newSessionToken(newConfig.webToken);
        }
        else if (change == PasswordChange::Remove)
        {
            newConfig.webPassword[0] = '\0';
            newConfig.webToken[0] = '\0';
        }
        // Keep this browser signed in: the new token ends every other session.
        if (change != PasswordChange::Keep && !apModeActive)
        {
            sendSessionCookie(newConfig.webToken);
        }
    }
    if (tabSubmitted(tab.c_str(), "connection", apModeActive))
    {
        parseWifiSettings(&newConfig, &wifiChanged);
        parseConnectionSettings(&newConfig, &cityChanged);
    }
    // HARDWARE FIRST, and it must stay that way. The panel arrangement lives on
    // the hardware tab (a boot-only property of the attached panels, same as the
    // wiring, and the two now cost one reboot between them), so any parser that
    // reads config->geometry must run after it. Otherwise a single tab == "all"
    // post -- the AP-mode path, which submits every field at once -- would read
    // the OLD arrangement, silently.
    //
    // num_deps used to be the reason named here; it no longer is, because
    // configClamp() bounds it against the FINAL geometry after every parser has
    // run. The rule survives its original instance: geometry is set here, and
    // readers come later.
    bool hardwareChanged = false;
    if (tabSubmitted(tab.c_str(), "hardware", apModeActive))
    {
        const HwProfile before = newConfig.hwProfile;
        parseHardwareSettings(&newConfig);
        // Arrangement and wiring both reach the driver once, in
        // DisplayManager::begin(), so either only takes effect on the next boot.
        // Reuse the existing restart-required page rather than pretending they
        // applied live -- and note these are TWO reasons, tracked separately,
        // because the restart page names each one it acted on.
        displaySizeChanged = (newConfig.geometry != currentConfig->geometry);
        hardwareChanged = (memcmp(&before, &newConfig.hwProfile, sizeof(HwProfile)) != 0);
    }
    if (tabSubmitted(tab.c_str(), "transit", apModeActive))
    {
        parseTransitSettings(&newConfig);
        parsePragueSettings(&newConfig);
        parseBerlinSettings(&newConfig);
        parseMqttSettings(&newConfig);
    }
    if (tabSubmitted(tab.c_str(), "display", apModeActive))
    {
        parseDisplaySettings(&newConfig);
    }
    if (tabSubmitted(tab.c_str(), "optional", apModeActive))
    {
        parseOptionalSettings(&newConfig);
    }

    newConfig.configured = true;

    // One clamp, after every parser, on the same function loadConfig() and the
    // JSON importer call. Before this each parser enforced its own ranges, which
    // is how weather refresh came to advertise min=5 max=120 on the form while
    // silently narrowing saves to 10..60 -- a UI offering a range it would not
    // keep. Ranges now live in exactly one place. The parsers keep only
    // form-level SEMANTICS (an absent checkbox meaning off, an enabled band
    // meaning at least one row), which are not ranges and do not belong here.
    configClamp(newConfig);

    // A save in setup mode always restarts, whatever changed. The page below and
    // the callback at the end must agree on this.
    //
    // hardwareChanged belongs here: the wiring reaches the driver only in
    // DisplayManager::begin(), so without a restart the profile is saved to NVS and
    // silently not applied.
    const bool needsRestart = apModeActive || wifiChanged || cityChanged || displaySizeChanged || hardwareChanged;
    if (needsRestart)
    {
        String html = FPSTR(HTML_HEADER);

        // Header
        html += "<div class='header'><div class='header-top'>";
        html += "<div class='header-title'><h1>SpojBoard</h1>";
        html += "<div class='header-subtitle'>Configuration Saved</div></div></div></div>";

        html += "<div class='content'>";

        // Main restart banner with loading animation
        html += "<div class='banner banner-info' style='margin-bottom:24px;'>";
        html += "<div class='status-dot' style='animation: pulse 1.5s ease-in-out infinite;'></div>";
        html += "<div style='flex:1;'><strong>Device is restarting...</strong></div>";
        html += "</div>";

        // Configuration change card.
        //
        // EVERY condition in the restart set above needs a line here. This used to be a
        // binary if(cityChanged)/else, so every reason added after it was written -- a
        // panel arrangement change, a wiring change -- announced "WiFi Network Changed"
        // and named an SSID nobody had touched. An else branch that asserts a SPECIFIC
        // cause is wrong for every cause somebody adds later, so the fallback below is
        // deliberately generic and therefore stays true.
        //
        // The reasons can co-occur (an AP-mode setup save, or any tab == "all" post),
        // so they are LISTED rather than selected between.
        html += "<div class='card'>";
        html += "<h2 style='margin-top:0; color:#67e8f9; font-size:18px;'>Restart Required</h2>";
        html += "<ul style='margin:12px 0; padding-left:20px; font-size:14px; line-height:1.8;'>";
        if (wifiChanged)
        {
            html += "<li>WiFi network &mdash; connecting to <strong style='color:#2ed573;'>" + String(newConfig.wifiSsid) + "</strong></li>";
        }
        if (cityChanged)
        {
            html += "<li>Transit provider &mdash; now <strong style='color:#2ed573;'>" + String(newConfig.city) + "</strong></li>";
        }
        if (displaySizeChanged)
        {
            html += "<li>Panel arrangement &mdash; now <strong style='color:#2ed573;'>" + String(geometryToken(newConfig.geometry)) + "</strong></li>";
        }
        if (hardwareChanged)
        {
            html += "<li>Panel wiring &mdash; the pin map and channel order reach the driver only at boot</li>";
        }
        if (!wifiChanged && !cityChanged && !displaySizeChanged && !hardwareChanged)
        {
            html += "<li>Setup complete &mdash; restarting to apply the saved settings</li>";
        }
        html += "</ul>";
        html += "</div>";

        // What to expect section
        html += "<div class='card' style='background:#0a0a0a; border:1px solid #333;'>";
        html += "<h3 style='margin-top:0; font-size:14px; color:#999; text-transform:uppercase; letter-spacing:0.5px;'>What to Expect</h3>";
        html += "<ul style='margin:8px 0; padding-left:20px; color:#999; font-size:13px; line-height:1.8;'>";
        html += "<li>Device restarts in <strong style='color:#f5f5f5;'>~3 seconds</strong></li>";
        html += "<li>Boot and connection takes <strong style='color:#f5f5f5;'>10-15 seconds</strong></li>";
        if (!apModeActive) {
            html += "<li>If WiFi fails, device returns to <strong style='color:#fcd34d;'>AP mode</strong></li>";
        }
        html += "<li>Access dashboard at device's new IP address</li>";
        html += "</ul>";
        html += "</div>";

        // Progress bar
        html += "<div style='margin:24px 0;'>";
        html += "<div style='background:#1a1a1a; height:6px; border-radius:3px; overflow:hidden;'>";
        html += "<div id='progress-bar' style='background:linear-gradient(90deg, #67e8f9, #2ed573); height:100%; width:0%; transition:width 15s linear;'></div>";
        html += "</div>";
        html += "<div id='status-text' style='text-align:center; margin-top:8px; color:#999; font-size:12px;'>Restarting device...</div>";
        html += "</div>";

        // Reconnect button (hidden initially)
        html += "<div id='reconnect-section' style='display:none; margin-top:24px;'>";
        html += "<button onclick='window.location=\"/\"' class='btn-primary' style='background:#2ed573;'>✓ Reconnect to Device</button>";
        html += "<p style='text-align:center; margin-top:12px; color:#666; font-size:12px;'>Click to return to the dashboard</p>";
        html += "</div>";

        html += "</div>"; // End content

        // Animation and auto-reconnect script
        html += "<style>";
        html += "@keyframes pulse { 0%, 100% { opacity: 1; } 50% { opacity: 0.3; } }";
        html += "</style>";
        html += "<script>";
        html += "setTimeout(function(){ document.getElementById('progress-bar').style.width='100%'; }, 100);";
        html += "setTimeout(function(){ document.getElementById('status-text').textContent='Waiting for device...'; }, 5000);";
        html += "setTimeout(function(){ ";
        html += "  document.getElementById('reconnect-section').style.display='block';";
        html += "  document.getElementById('status-text').textContent='Device should be ready';";
        html += "}, 15000);";
        html += "</script>";

        html += FPSTR(HTML_FOOTER);
        server->send(200, "text/html", html);
    }
    else
    {
        // Normal save without WiFi change - send JSON response for AJAX handling
        server->send(200, "application/json", "{\"success\":true,\"message\":\"Configuration saved\"}");
    }

    // Call the callback to notify main.cpp
    onSaveCallback(newConfig, needsRestart, tab.c_str());
}

// ============================================================================
// Config Parsing Helper Methods
// ============================================================================

void ConfigWebServer::parseWifiSettings(Config* config, bool* wifiChanged)
{
    if (server->hasArg("ssid"))
    {
        String newSsid = server->arg("ssid");
        if (newSsid != config->wifiSsid)
        {
            *wifiChanged = true;
        }
        strlcpy(config->wifiSsid, newSsid.c_str(), sizeof(config->wifiSsid));
    }

    if (server->hasArg("password") && server->arg("password").length() > 0)
    {
        strlcpy(config->wifiPassword, server->arg("password").c_str(), sizeof(config->wifiPassword));
        *wifiChanged = true;
    }
}

void ConfigWebServer::parseConnectionSettings(Config* config, bool* cityChanged)
{
    if (server->hasArg("city"))
    {
        String newCity = server->arg("city");
        if (newCity == "Berlin" || newCity == "Prague" || newCity == "MQTT")
        {
            if (newCity != config->city)
            {
                *cityChanged = true;
            }
            strlcpy(config->city, newCity.c_str(), sizeof(config->city));
        }
        else
        {
            strlcpy(config->city, "Prague", sizeof(config->city));
        }
    }
}

void ConfigWebServer::parseTransitSettings(Config* config)
{
    if (server->hasArg("refresh"))
    {
        config->refreshInterval = server->arg("refresh").toInt();
    }

    if (server->hasArg("min_dep_time"))
    {
        config->minDepartureTime = server->arg("min_dep_time").toInt();
    }
}

void ConfigWebServer::parseDisplaySettings(Config* config)
{
    if (server->hasArg("brightness"))
    {
        config->brightness = server->arg("brightness").toInt();
    }

    if (server->hasArg("num_deps"))
    {
        // Bounded against the geometry by configClamp() after every parser has
        // run, which is strictly better than doing it here: it uses the FINAL
        // arrangement rather than whatever this tab happened to see.
        config->numDepartures = server->arg("num_deps").toInt();
    }

    if (server->hasArg("language"))
    {
        String lang = server->arg("language");
        if (lang == "cs" || lang == "de" || lang == "en")
        {
            strlcpy(config->language, lang.c_str(), sizeof(config->language));
        }
        else
        {
            strlcpy(config->language, "en", sizeof(config->language));
        }
    }

    // Checkboxes: absent == unchecked. Safe ONLY because tabSubmitted() guarantees
    // this function runs solely when the display tab was actually submitted -- it
    // used to also run on any tab == "all" post, including AP mode's, which renders
    // no display tab and so cleared all three.
    config->showPlatform = server->hasArg("show_platform");
    config->scrollEnabled = server->hasArg("scroll_enabled");
    config->showMultipleTimes = server->hasArg("show_multi_times");

    // Line color map (always update when not in AP mode to handle empty case).
    // Belt-and-braces since tabSubmitted() stops this whole function running in AP
    // mode -- kept because an empty map is meaningful here and a wrong one is not.
    if (!apModeActive)
    {
        String colorMapValue = server->hasArg("line_color_map")
                               ? server->arg("line_color_map")
                               : "";
        strlcpy(config->lineColorMap, colorMapValue.c_str(), sizeof(config->lineColorMap));

        logTimestamp();
        Serial.print("Line color map updated: ");
        Serial.println(strlen(config->lineColorMap) > 0 ? config->lineColorMap : "(empty - using defaults)");
    }

    // Platform symbol map
    if (!apModeActive)
    {
        String symbolMapValue = server->hasArg("platform_symbol_map")
                                ? server->arg("platform_symbol_map")
                                : "";
        strlcpy(config->platformSymbolMap, symbolMapValue.c_str(), sizeof(config->platformSymbolMap));
    }
}

void ConfigWebServer::parseHardwareSettings(Config* config)
{
    // Panel arrangement (TA-0303). It sits on the hardware tab rather than the
    // display tab because it describes the PANELS, not what is drawn on them --
    // it is set once at assembly and, like the wiring below, only read at boot.
    // Keeping the two together means changing both costs one reboot, not two.
    if (server->hasArg("panel_geom"))
    {
        // Names the ARRANGEMENT, not the pixel size -- 4x 64x32 and 2x 64x64 are
        // both 128x64 and are not interchangeable (TA-0303).
        const int g = server->arg("panel_geom").toInt();
        if (g >= 1 && g <= 3)
        {
            config->geometry = (PanelGeometry)g;
            config->panelRows = geometryPanelRows(config->geometry);
        }
    }

    // Panel wiring (TA-0302). Nothing here is trusted: an out-of-range order
    // would index past the permutation table, and an invalid pin map is dropped
    // by hwResolvePins() at boot rather than reaching the driver.
    if (server->hasArg("hw_rgb_order"))
    {
        const int order = server->arg("hw_rgb_order").toInt();
        if (order >= 0 && order <= (int)RgbOrder::BGR)
        {
            config->hwProfile.order = (RgbOrder)order;
        }
    }

    if (server->hasArg("hw_driver"))
    {
        const int drv = server->arg("hw_driver").toInt();
        if (drv >= 0 && drv <= 5)
        {
            config->hwProfile.driver = (uint8_t)drv;
        }
    }

    // A checkbox absent from the POST means unchecked -- correct here, because
    // the whole tab is submitted together.
    config->hwProfile.useCustomPins = server->hasArg("hw_custom_pins");

    struct PinArg
    {
        const char* name;
        int8_t HubPins::*field;
    };
    static const PinArg PIN_ARGS[] = {
        {"hw_r1", &HubPins::r1}, {"hw_g1", &HubPins::g1}, {"hw_b1", &HubPins::b1},
        {"hw_r2", &HubPins::r2}, {"hw_g2", &HubPins::g2}, {"hw_b2", &HubPins::b2},
        {"hw_a", &HubPins::a},   {"hw_b", &HubPins::b},   {"hw_c", &HubPins::c},
        {"hw_d", &HubPins::d},   {"hw_e", &HubPins::e},   {"hw_lat", &HubPins::lat},
        {"hw_oe", &HubPins::oe}, {"hw_clk", &HubPins::clk},
    };

    HubPins pins = config->hwProfile.pins;
    for (const PinArg& pa : PIN_ARGS)
    {
        if (!server->hasArg(pa.name))
        {
            continue;
        }

        // hwParsePin, NOT String::toInt(). toInt() returns 0 on garbage, and 0
        // passes a 0..48 range guard -- so "abc" would silently become GPIO 0,
        // which is a real pin AND the boot strapping pin. hwValidatePins
        // deliberately does not reject strapping pins (these boards drive
        // GPIO 45 as the A line), so nothing downstream catches it. A field
        // that will not parse leaves its pin untouched. The range guard still
        // earns its place: a 4-digit parse succeeds and would truncate on the
        // cast to int8_t.
        int v = 0;
        if (hwParsePin(server->arg(pa.name).c_str(), &v) && v >= 0 && v <= 48)
        {
            pins.*(pa.field) = (int8_t)v;
        }
    }

    // Store what the user typed either way -- the form must show it back on the
    // next render so a typo is visible and fixable. Whether it is USED is
    // decided at boot by hwResolvePins(), which falls back to the compiled map.
    config->hwProfile.pins = pins;
}

void ConfigWebServer::parseOptionalSettings(Config* config)
{
    // Debug mode checkbox
    config->debugMode = server->hasArg("debug_mode");

    // Weather settings (absorbed from old parseWeatherSettings)
    config->weatherEnabled = server->hasArg("weather_enabled");

    if (server->hasArg("weather_lat"))
    {
        String latStr = server->arg("weather_lat");
        latStr.replace(",", ".");
        config->weatherLatitude = latStr.toFloat();
        if (config->weatherLatitude < -90.0f)
            config->weatherLatitude = -90.0f;
        if (config->weatherLatitude > 90.0f)
            config->weatherLatitude = 90.0f;
    }

    if (server->hasArg("weather_lon"))
    {
        String lonStr = server->arg("weather_lon");
        lonStr.replace(",", ".");
        config->weatherLongitude = lonStr.toFloat();
        if (config->weatherLongitude < -180.0f)
            config->weatherLongitude = -180.0f;
        if (config->weatherLongitude > 180.0f)
            config->weatherLongitude = 180.0f;
    }

    if (server->hasArg("weather_refresh"))
    {
        config->weatherRefreshInterval = server->arg("weather_refresh").toInt();
    }

    // Rest mode periods
    if (server->hasArg("rest_periods"))
    {
        String restPeriods = server->arg("rest_periods");
        if (restPeriods.length() < sizeof(config->restModePeriods))
        {
            strlcpy(config->restModePeriods, restPeriods.c_str(), sizeof(config->restModePeriods));
        }
        else
        {
            logTimestamp();
            debugPrintln("RestMode: Config string too long, truncating");
            strlcpy(config->restModePeriods, restPeriods.c_str(), sizeof(config->restModePeriods));
        }
    }
}

void ConfigWebServer::parsePragueSettings(Config* config)
{
    String selectedCity = String(config->city);

    if (server->hasArg("api_key") && server->arg("api_key").length() > 0)
    {
        String apiKeyValue = server->arg("api_key");
        // Only save if it's not the placeholder dots (visual feedback, not actual key)
        if (apiKeyValue != "****" && selectedCity == "Prague")
        {
            strlcpy(config->pragueApiKey, apiKeyValue.c_str(), sizeof(config->pragueApiKey));
        }
    }

    if (server->hasArg("prague_stops") && selectedCity == "Prague")
    {
        String stops = server->arg("prague_stops");
        strlcpy(config->pragueStopIds, stops.c_str(), sizeof(config->pragueStopIds));
    }
}

void ConfigWebServer::parseBerlinSettings(Config* config)
{
    String selectedCity = String(config->city);

    if (server->hasArg("berlin_stops") && selectedCity == "Berlin")
    {
        String stops = server->arg("berlin_stops");
        strlcpy(config->berlinStopIds, stops.c_str(), sizeof(config->berlinStopIds));
    }
}

void ConfigWebServer::parseMqttSettings(Config* config)
{
    String selectedCity = String(config->city);

    // Only parse MQTT settings if city is MQTT
    if (selectedCity != "MQTT")
        return;

    if (server->hasArg("mqtt_broker"))
        strlcpy(config->mqttBroker, server->arg("mqtt_broker").c_str(), sizeof(config->mqttBroker));

    if (server->hasArg("mqtt_port"))
    {
        config->mqttPort = server->arg("mqtt_port").toInt();
    }

    if (server->hasArg("mqtt_user"))
        strlcpy(config->mqttUsername, server->arg("mqtt_user").c_str(), sizeof(config->mqttUsername));

    if (server->hasArg("mqtt_pass") && server->arg("mqtt_pass").length() > 0)
        strlcpy(config->mqttPassword, server->arg("mqtt_pass").c_str(), sizeof(config->mqttPassword));

    if (server->hasArg("mqtt_req_topic"))
        strlcpy(config->mqttRequestTopic, server->arg("mqtt_req_topic").c_str(), sizeof(config->mqttRequestTopic));

    if (server->hasArg("mqtt_resp_topic"))
        strlcpy(config->mqttResponseTopic, server->arg("mqtt_resp_topic").c_str(), sizeof(config->mqttResponseTopic));

    if (server->hasArg("mqtt_eta_mode"))
        config->mqttUseEtaMode = (server->arg("mqtt_eta_mode") == "1");

    // Parse JSON field mappings
    if (server->hasArg("mqtt_fld_line"))
        strlcpy(config->mqttFieldLine, server->arg("mqtt_fld_line").c_str(), sizeof(config->mqttFieldLine));

    if (server->hasArg("mqtt_fld_dest"))
        strlcpy(config->mqttFieldDestination, server->arg("mqtt_fld_dest").c_str(), sizeof(config->mqttFieldDestination));

    if (server->hasArg("mqtt_fld_eta"))
        strlcpy(config->mqttFieldEta, server->arg("mqtt_fld_eta").c_str(), sizeof(config->mqttFieldEta));

    if (server->hasArg("mqtt_fld_time"))
        strlcpy(config->mqttFieldTimestamp, server->arg("mqtt_fld_time").c_str(), sizeof(config->mqttFieldTimestamp));

    if (server->hasArg("mqtt_fld_plat"))
        strlcpy(config->mqttFieldPlatform, server->arg("mqtt_fld_plat").c_str(), sizeof(config->mqttFieldPlatform));

    if (server->hasArg("mqtt_fld_ac"))
        strlcpy(config->mqttFieldAC, server->arg("mqtt_fld_ac").c_str(), sizeof(config->mqttFieldAC));
}


void ConfigWebServer::handleRefresh()
{
    if (onRefreshCallback != nullptr)
    {
        onRefreshCallback();
    }

    server->sendHeader("Location", "/");
    server->send(302, "text/plain", "");
}

void ConfigWebServer::handleHwTest()
{
    if (onHwTestCallback != nullptr)
    {
        onHwTestCallback();
        server->send(200, "application/json", "{\"ok\":true}");
    }
    else
    {
        server->send(503, "application/json", "{\"ok\":false,\"error\":\"not wired\"}");
    }
}

void ConfigWebServer::handleResetDisplayPins()
{
    // The recovery path that needs no working panel: restore the compiled map
    // and reboot. Deliberately not gated on the current profile being invalid --
    // a VALID map can still be the wrong one, and that is the case where the
    // user cannot see anything to tell us so.
    if (currentConfig == nullptr || onSaveCallback == nullptr)
    {
        server->send(503, "application/json", "{\"ok\":false,\"error\":\"not wired\"}");
        return;
    }

    Config& newConfig = workingCopy(*currentConfig);
    newConfig.hwProfile.useCustomPins = false;
    newConfig.hwProfile.pins = hwCompiledDefaultPins();
    newConfig.hwProfile.order = hwDefaultRgbOrder(newConfig.geometry);
    newConfig.hwProfile.driver = 0;

    server->send(200, "application/json", "{\"ok\":true,\"rebooting\":true}");
    // needsRestart is false ON PURPOSE: this handler restarts itself below, after the
    // response is on the wire. Passing true would restart inside the callback instead,
    // which is the same outcome by a less obvious route -- not a missing flag.
    onSaveCallback(newConfig, false, "hardware");

    delay(500);
    ESP.restart();
}

void ConfigWebServer::handleReboot()
{
    String html = FPSTR(HTML_HEADER);

    // Header
    html += "<div class='header'><div class='header-top'>";
    html += "<div class='header-title'><h1>SpojBoard</h1>";
    html += "<div class='header-subtitle'>Manual Reboot</div></div></div></div>";

    html += "<div class='content'>";

    // Main reboot banner with loading animation
    html += "<div class='banner banner-info' style='margin-bottom:24px;'>";
    html += "<div class='status-dot' style='animation: pulse 1.5s ease-in-out infinite;'></div>";
    html += "<div style='flex:1;'><strong>Device is rebooting...</strong></div>";
    html += "</div>";

    // Reboot reason card
    html += "<div class='card'>";
    html += "<h2 style='margin-top:0; color:#67e8f9; font-size:18px;'>🔄 System Reboot</h2>";
    html += "<p style='color:#999; font-size:13px;'>A manual reboot has been initiated. The device will restart and reload all configurations.</p>";
    html += "</div>";

    // What to expect section
    html += "<div class='card' style='background:#0a0a0a; border:1px solid #333;'>";
    html += "<h3 style='margin-top:0; font-size:14px; color:#999; text-transform:uppercase; letter-spacing:0.5px;'>What to Expect</h3>";
    html += "<ul style='margin:8px 0; padding-left:20px; color:#999; font-size:13px; line-height:1.8;'>";
    html += "<li>Device reboots in <strong style='color:#f5f5f5;'>~3 seconds</strong></li>";
    html += "<li>Boot process takes <strong style='color:#f5f5f5;'>10-15 seconds</strong></li>";
    html += "<li>Configuration and settings are preserved</li>";
    html += "<li>Device reconnects to WiFi automatically</li>";
    html += "</ul>";
    html += "</div>";

    // Progress bar
    html += "<div style='margin:24px 0;'>";
    html += "<div style='background:#1a1a1a; height:6px; border-radius:3px; overflow:hidden;'>";
    html += "<div id='progress-bar' style='background:linear-gradient(90deg, #67e8f9, #2ed573); height:100%; width:0%; transition:width 15s linear;'></div>";
    html += "</div>";
    html += "<div id='status-text' style='text-align:center; margin-top:8px; color:#999; font-size:12px;'>Rebooting device...</div>";
    html += "</div>";

    // Reconnect button (hidden initially)
    html += "<div id='reconnect-section' style='display:none; margin-top:24px;'>";
    html += "<button onclick='window.location=\"/\"' class='btn-primary' style='background:#2ed573;'>✓ Reconnect to Device</button>";
    html += "<p style='text-align:center; margin-top:12px; color:#666; font-size:12px;'>Click to return to the dashboard</p>";
    html += "</div>";

    html += "</div>"; // End content

    // Animation and auto-reconnect script
    html += "<style>";
    html += "@keyframes pulse { 0%, 100% { opacity: 1; } 50% { opacity: 0.3; } }";
    html += "</style>";
    html += "<script>";
    html += "setTimeout(function(){ document.getElementById('progress-bar').style.width='100%'; }, 100);";
    html += "setTimeout(function(){ document.getElementById('status-text').textContent='Waiting for device...'; }, 5000);";
    html += "setTimeout(function(){ ";
    html += "  document.getElementById('reconnect-section').style.display='block';";
    html += "  document.getElementById('status-text').textContent='Device should be ready';";
    html += "}, 15000);";
    html += "</script>";

    html += FPSTR(HTML_FOOTER);
    server->send(200, "text/html", html);

    if (onRebootCallback != nullptr)
    {
        onRebootCallback();
    }
}

void ConfigWebServer::handleClearConfig()
{
    // Type-to-confirm, enforced SERVER-side (TA-0307). The disabled button in
    // the UI is a courtesy; THIS is the guard. A destructive endpoint whose
    // only protection is a dialog in the page that calls it is protected
    // against nothing -- any stray POST wipes the device.
    if (server->arg("confirm") != "RESET")
    {
        server->send(400, "application/json", "{\"ok\":false,\"error\":\"Factory reset requires confirm=RESET\"}");
        return;
    }

    // Opt-ins to KEEP, mirroring the import's opt-ins to RESTORE. Both default
    // off, so an unqualified reset is still a full factory reset.
    const bool keepWifi = (server->arg("keep_wifi") == "1");
    const bool keepDisplay = (server->arg("keep_display") == "1");

    String html = FPSTR(HTML_HEADER);

    // Header
    html += "<div class='header'><div class='header-top'>";
    html += "<div class='header-title'><h1>SpojBoard</h1>";
    html += "<div class='header-subtitle'>";
    html += (keepWifi || keepDisplay) ? "Settings Reset" : "Factory Reset";
    html += "</div></div></div></div>";

    html += "<div class='content'>";

    // Warning banner
    html += "<div class='banner banner-error' style='margin-bottom:24px;'>";
    html += "<div class='status-dot' style='animation: pulse 1.5s ease-in-out infinite;'></div>";
    html += "<div style='flex:1;'><strong>";
    html += (keepWifi || keepDisplay) ? "Erasing settings..." : "Erasing all settings...";
    html += "</strong></div>";
    html += "</div>";

    // Reset details card
    html += "<div class='card' style='border:2px solid #fb7185;'>";
    html += "<h2 style='margin-top:0; color:#fb7185; font-size:18px;'>⚠️ ";
    html += (keepWifi || keepDisplay) ? "Reset in Progress" : "Factory Reset in Progress";
    html += "</h2>";
    if (keepWifi || keepDisplay)
    {
        html += "<p style='margin:12px 0; font-size:14px; color:#f5f5f5;'>Settings have been <strong "
                "style='color:#fb7185;'>permanently erased</strong> from flash memory, except the ones listed as "
                "kept below.</p>";
        html += "<p style='color:#999; font-size:13px;'>The device will reboot and you will need to reconfigure "
                "everything else from scratch.</p>";
    }
    else
    {
        html += "<p style='margin:12px 0; font-size:14px; color:#f5f5f5;'>All configuration data has been <strong "
                "style='color:#fb7185;'>permanently erased</strong> from flash memory.</p>";
        html += "<p style='color:#999; font-size:13px;'>The device will reboot into AP (setup) mode. You'll need to "
                "reconfigure everything from scratch.</p>";
    }
    html += "</div>";

    // What was cleared
    html += "<div class='card' style='background:#0a0a0a; border:1px solid #333;'>";
    html += "<h3 style='margin-top:0; font-size:14px; color:#999; text-transform:uppercase; letter-spacing:0.5px;'>Settings Cleared</h3>";
    html += "<ul style='margin:8px 0; padding-left:20px; color:#999; font-size:13px; line-height:1.8;'>";
    if (!keepWifi)
    {
        html += "<li><strong style='color:#fb7185;'>WiFi credentials</strong> (network name and password)</li>";
    }
    if (currentConfig != nullptr && currentConfig->webPassword[0] != '\0')
    {
        html += "<li><strong style='color:#fb7185;'>Device password</strong> (this page opens without one again)</li>";
    }
    html += "<li><strong style='color:#fb7185;'>Transit provider settings</strong> (API keys, stop IDs)</li>";
    html += "<li><strong style='color:#fb7185;'>Display preferences</strong> (brightness, colors, language)</li>";
    if (!keepDisplay)
    {
        html += "<li><strong style='color:#fb7185;'>Panel arrangement and wiring</strong></li>";
    }
    html += "<li><strong style='color:#fb7185;'>All custom configurations</strong></li>";
    html += "</ul>";
    html += "</div>";

    // Say what SURVIVED, not only what went. After a partial reset the difference
    // decides whether the user should be looking for a hotspot or for the old IP.
    if (keepWifi || keepDisplay)
    {
        html += "<div class='card' style='background:#0a0a0a; border:1px solid #333;'>";
        html += "<h3 style='margin-top:0; font-size:14px; color:#999; text-transform:uppercase; "
                "letter-spacing:0.5px;'>Kept</h3>";
        html += "<ul style='margin:8px 0; padding-left:20px; color:#999; font-size:13px; line-height:1.8;'>";
        if (keepWifi)
        {
            html += "<li><strong style='color:#4ade80;'>WiFi credentials</strong> &mdash; the device rejoins your "
                    "network instead of starting a hotspot</li>";
        }
        if (keepDisplay)
        {
            html += "<li><strong style='color:#4ade80;'>Panel arrangement and wiring</strong> &mdash; the display "
                    "comes back looking the same</li>";
        }
        html += "</ul>";
        html += "</div>";
    }

    // What to expect
    html += "<div class='card' style='background:#0a0a0a; border:1px solid #333;'>";
    html += "<h3 style='margin-top:0; font-size:14px; color:#999; text-transform:uppercase; letter-spacing:0.5px;'>What to Expect</h3>";
    html += "<ul style='margin:8px 0; padding-left:20px; color:#999; font-size:13px; line-height:1.8;'>";
    html += "<li>Device reboots in <strong style='color:#f5f5f5;'>~10 seconds</strong></li>";
    if (keepWifi)
    {
        html += "<li>Rejoins <strong style='color:#67e8f9;'>" + escapeHtml(currentConfig->wifiSsid)
                + "</strong> on the same address as before</li>";
        html += "<li>Shows <strong style='color:#fcd34d;'>Setup Required</strong> until a transit source is "
                "configured</li>";
        html += "<li>Reopen this page at that address to finish setup</li>";
    }
    else
    {
        html += "<li>Boots into <strong style='color:#fcd34d;'>AP (setup) mode</strong></li>";
        html += "<li>Creates WiFi hotspot: <strong style='color:#67e8f9;'>SpojBoard-XXXX</strong></li>";
        html += "<li>Connect to hotspot and configure from scratch</li>";
    }
    html += "</ul>";
    html += "</div>";

    // Progress bar
    html += "<div style='margin:24px 0;'>";
    html += "<div style='background:#1a1a1a; height:6px; border-radius:3px; overflow:hidden;'>";
    html += "<div id='progress-bar' style='background:linear-gradient(90deg, #fb7185, #fcd34d); height:100%; width:0%; transition:width 15s linear;'></div>";
    html += "</div>";
    html += "<div id='status-text' style='text-align:center; margin-top:8px; color:#999; font-size:12px;'>Erasing configuration...</div>";
    html += "</div>";

    // AP mode instructions (shown after delay)
    html += "<div id='ap-instructions' style='display:none; margin-top:24px;'>";
    html += "<div class='banner banner-warning'>";
    html += "<div style='flex:1;'>";
    if (keepWifi)
    {
        html += "<strong>Device is back on your network</strong><br>";
        html += "<span style='font-size:12px; opacity:0.8;'>Same address as before &mdash; reload this page to "
                "finish setup</span>";
    }
    else
    {
        html += "<strong>Device is now in AP mode</strong><br>";
        html += "<span style='font-size:12px; opacity:0.8;'>Look for WiFi network: "
                "<strong>SpojBoard-XXXX</strong></span>";
    }
    html += "</div></div>";
    if (!keepWifi)
    {
        html += "<p style='text-align:center; margin-top:12px; color:#666; font-size:12px;'>Connect to the hotspot "
                "to begin setup</p>";
    }
    html += "</div>";

    html += "</div>"; // End content

    // Animation script
    html += "<style>";
    html += "@keyframes pulse { 0%, 100% { opacity: 1; } 50% { opacity: 0.3; } }";
    html += "</style>";
    html += "<script>";
    html += "setTimeout(function(){ document.getElementById('progress-bar').style.width='100%'; }, 100);";
    html += "setTimeout(function(){ document.getElementById('status-text').textContent='Rebooting into AP mode...'; }, 8000);";
    html += "setTimeout(function(){ ";
    html += "  document.getElementById('ap-instructions').style.display='block';";
    html += "  document.getElementById('status-text').textContent='Setup mode active';";
    html += "}, 15000);";
    html += "</script>";

    html += FPSTR(HTML_FOOTER);
    server->send(200, "text/html", html);

    // Clear config from NVS, honouring the keep-flags
    clearConfig(keepWifi, keepDisplay);

    // Reboot after a short delay
    delay(10000);
    ESP.restart();
}

// ============================================================================
// Config backup: export / import (TA-0307)
// ============================================================================

void ConfigWebServer::handleConfigExport()
{
    if (currentConfig == nullptr)
    {
        server->send(500, "application/json", "{\"ok\":false,\"error\":\"No configuration loaded\"}");
        return;
    }

    // HEAP, not stack. This runs on the loop task, whose stack is 8KB, and
    // sizeof(Config) alone is 2,464 bytes of it -- putting a multi-KB buffer
    // beside that is the documented BeerBoard near-miss. Measured worst case
    // for the document is 3,557 bytes; the cap gives 2.3x headroom.
    char* buf = (char*)malloc(CONFIG_JSON_MAX_BYTES);
    if (buf == nullptr)
    {
        server->send(503, "application/json", "{\"ok\":false,\"error\":\"Out of memory\"}");
        return;
    }

    const size_t written = configToJson(*currentConfig, VARIANT_NAME, FIRMWARE_RELEASE, buf, CONFIG_JSON_MAX_BYTES);
    if (written == 0)
    {
        free(buf);
        server->send(500, "application/json", "{\"ok\":false,\"error\":\"Could not serialize configuration\"}");
        return;
    }

    // Name the file after the device, so a drawer full of backups from several
    // units stays tellable apart. Same device code as the hostname and AP SSID.
    char disposition[96];
    snprintf(disposition, sizeof(disposition), "attachment; filename=\"spojboard-%s-config.json\"",
             WiFiManager::getDeviceCode());
    server->sendHeader("Content-Disposition", disposition);
    server->send(200, "application/json", buf);
    free(buf);

    logTimestamp();
    debugPrintln("Config exported");
}

void ConfigWebServer::handleConfigImport()
{
    if (currentConfig == nullptr)
    {
        server->send(500, "application/json", "{\"ok\":false,\"error\":\"No configuration loaded.\"}");
        return;
    }

    // The body arrives as a raw JSON document, NOT a form. WebServer stores an
    // unrecognised content type whole under "plain" (Parsing.cpp), which is
    // what avoids urlencoding roughly doubling a 4KB config on the wire and
    // building three large heap buffers to decode it again.
    const String body = server->arg("plain");
    if (body.length() == 0)
    {
        server->send(400, "application/json", "{\"ok\":false,\"error\":\"Empty request body.\"}");
        return;
    }
    if (body.length() > CONFIG_JSON_MAX_BYTES)
    {
        // Note this cannot PREVENT the allocation -- WebServer mallocs the body
        // during request parsing, before any handler runs. It prevents the far
        // larger one that parsing it would need.
        server->send(413, "application/json", "{\"ok\":false,\"error\":\"Backup file is too large.\"}");
        return;
    }

    // Opt-ins ride in the query string because the body is the document itself.
    ConfigImportOptions options = {};
    options.restoreGeometry = (server->arg("geometry") == "1");
    options.restoreWiring = (server->arg("wiring") == "1");

    // Start from what the device has NOW, so any field the file omits keeps its
    // current value rather than reverting to a default.
    Config& incoming = workingCopy(*currentConfig);

    const ConfigImportResult result = configFromJson(body.c_str(), incoming, VARIANT_NAME, options);

    if (result.status != ConfigImportStatus::Ok)
    {
        // Nothing has been written: configFromJson applied onto a COPY, and we
        // only reach saveConfig() below on Ok. NVS is byte-identical here.
        const char* reason = "Could not read that file.";
        switch (result.status)
        {
        case ConfigImportStatus::ParseFailed:
            reason = "That file is not valid JSON, or is truncated or too large.";
            break;
        case ConfigImportStatus::NotAnObject:
            reason = "That file is valid JSON but is not a SpojBoard configuration.";
            break;
        case ConfigImportStatus::SchemaTooNew:
            reason = "That backup was written by a newer firmware than this one.";
            break;
        default:
            break;
        }
        String err = "{\"ok\":false,\"error\":\"";
        err += reason;
        err += "\"}";
        server->send(400, "application/json", err);
        return;
    }

    saveConfig(incoming);

    String json = "{\"ok\":true,\"fields\":";
    json += String(result.fieldsApplied);
    json += ",\"boardMismatch\":";
    json += result.boardMismatch ? "true" : "false";
    json += ",\"wiringRefused\":";
    json += result.wiringRefused ? "true" : "false";
    json += ",\"geometryApplied\":";
    json += result.geometryApplied ? "true" : "false";
    json += ",\"wiringApplied\":";
    json += result.wiringApplied ? "true" : "false";
    json += ",\"fileBoard\":\"";
    json += result.fileBoard;
    json += "\"}";
    server->send(200, "application/json", json);

    logTimestamp();
    debugPrintln("Config imported - rebooting to apply");

    // Reboot rather than applying live: loadConfig() is the only validator, and
    // a reboot is what guarantees every imported value goes through it before
    // anything reads it.
    delay(2000);
    ESP.restart();
}

void ConfigWebServer::handleUpdate()
{
    // Block OTA upload in AP mode (security measure)
    if (apModeActive)
    {
        server->send(403, "text/html", buildUpdateBlockedPage());
        return;
    }

    server->send(200, "text/html", buildUpdatePage());
}

void ConfigWebServer::otaProgressCallback(size_t progress, size_t total)
{
    // Static callback that forwards to instance method
    if (instanceForCallback != nullptr && instanceForCallback->displayManager != nullptr)
    {
        instanceForCallback->displayManager->drawOTAProgress(progress, total);
    }
}

void ConfigWebServer::handleUpdateProgress()
{
    // This function is called during upload to process chunks
    // It should NOT send any HTTP responses

    if (otaManager == nullptr)
    {
        return;
    }

    // Block uploads in AP mode
    if (apModeActive)
    {
        return;
    }

    // Only a multipart body carries a file.
    if (!isMultipartUpload(server->header("Content-Type").c_str()))
    {
        return;
    }

    // Decided when a file starts, before anything of it is read, so nothing of a
    // refused one reaches flash. An upload already admitted is not asked again: its
    // final "aborted" call arrives when the connection, and with it the address to
    // compare against, may be gone. The answer is sent later, by admitRequest().
    if (server->upload().status == UPLOAD_FILE_START)
    {
        uploadAdmitted = checkRequest() == GuardVerdict::Allow && checkSession() == AccessVerdict::Allow;
    }
    if (!uploadAdmitted)
    {
        return;
    }

    // Let OTA manager handle the upload with progress callback
    otaManager->handleUpload(server, otaProgressCallback);
}

void ConfigWebServer::handleUpdateComplete()
{
    // This function is called once after upload completes
    // It sends the final HTTP response

    if (otaManager == nullptr)
    {
        server->send(500, "text/plain", "OTA manager not initialized");
        return;
    }

    // Block uploads in AP mode
    if (apModeActive)
    {
        server->send(403, "text/plain", "OTA updates disabled in AP mode");
        return;
    }

    const UploadOutcome outcome =
        uploadOutcome(server->header("Content-Type").c_str(), otaManager->isInstalled(), otaManager->getError());

    if (outcome == UploadOutcome::NoFile)
    {
        server->send(400, "text/html", buildUpdateErrorPage("No firmware file received"));
    }
    else if (outcome == UploadOutcome::Failed)
    {
        server->send(500, "text/html", buildUpdateErrorPage(otaManager->getError()));
    }
    else
    {
        // Success
        server->send(200, "text/html", buildUpdateSuccessPage());

        // Reboot after a short delay
        delay(10000);
        ESP.restart();
    }
}

void ConfigWebServer::handleNotFound()
{
    // Captive portal redirect - redirect all unknown requests to root
    if (apModeActive)
    {
        server->sendHeader("Location", "http://192.168.4.1/");
        server->send(302, "text/plain", "");
    }
    else
    {
        server->sendHeader("Location", "/");
        server->send(302, "text/plain", "");
    }
}

void ConfigWebServer::githubOtaProgressCallback(size_t progress, size_t total)
{
    // Static callback that forwards to instance method
    if (instanceForCallback != nullptr &&
        instanceForCallback->displayManager != nullptr)
    {
        instanceForCallback->displayManager->drawOTAProgress(progress, total);
    }
}

// Geometry token for the panel arrangement this device is configured for, in
// the same vocabulary as a release asset name (<panels>x<panel height>).
//
// Only used to PRESELECT an option in the update UI -- an r9 binary runs at any
// geometry, so nothing here gates what can be installed.
//
// Since TA-0303 this reads the runtime geometry setting. The old panelRows
// could not express it -- panelRows counts ROWS of pixels, so 4x 64x32 and
// 2x 64x64 are both 2 and both 128x64 -- which is why `geometry` names the
// arrangement instead of counting rows.
static const char* currentDisplayToken(const Config* cfg)
{
    return geometryToken(cfg ? cfg->geometry : PanelGeometry::Chain2x32);
}

// static: ReleaseInfo is ~3KB with its options array and the handlers run on the
// loop task, whose 8KB stack already carries WebServer's frames. Shared by both
// update handlers, which never run at the same time and each refill it.
static GitHubOTA::ReleaseInfo releaseInfo;
static bool haveReleaseInfo = false;
static uint32_t releaseInfoAt = 0; // millis() when it was filled

static void refreshReleaseInfo(GitHubOTA* ota)
{
    ota->checkForUpdate(FIRMWARE_RELEASE, releaseInfo);
    haveReleaseInfo = true;
    releaseInfoAt = millis();
}

void ConfigWebServer::handleCheckUpdate()
{
    // Block if in AP mode
    if (apModeActive)
    {
        server->send(403, "application/json", "{\"error\":\"Updates not available in AP mode\"}");
        return;
    }

    // Only a script on the device's own page can add this header to a request:
    // from any other page the browser asks for permission first and gets none.
    const bool fromOwnPage = server->header("X-Requested-With").length() > 0;
    if (updateCheckDue(fromOwnPage, haveReleaseInfo, millis() - releaseInfoAt))
    {
        logTimestamp();
        Serial.println("Checking for GitHub updates...");
        refreshReleaseInfo(githubOTA);
    }

    // Build JSON response using ApiHandlers
    String json = buildCheckUpdateJson(releaseInfo, currentDisplayToken(currentConfig));

    server->send(200, "application/json", json);
}

void ConfigWebServer::handleDownloadUpdate()
{
    // Block if in AP mode
    if (apModeActive)
    {
        server->send(403, "application/json", "{\"success\":false,\"error\":\"Updates not available in AP mode\"}");
        return;
    }

    const auto refuse = [this](int code, const char* reason)
    {
        server->send(code, "application/json",
                     String("{\"success\":false,\"error\":\"") + escapeJsonString(reason) + "\"}");
    };

    // Parse JSON request body
    String assetUrl;
    size_t expectedSize = 0;
    {
        DynamicJsonDocument request(1024);
        if (!deserializeJson(request, server->arg("plain")))
        {
            assetUrl = request["assetUrl"] | "";
            expectedSize = request["expectedSize"] | 0;
        }
    }

    if (assetUrl.length() == 0 || expectedSize == 0)
    {
        refuse(400, "Invalid request parameters");
        return;
    }
    if (!otaAssetUrlAllowed(assetUrl.c_str()))
    {
        refuse(400, "Not a SpojBoard release address");
        return;
    }

    // The request only says WHICH asset to install. What it must contain, its
    // size and digest, is read from GitHub here.
    refreshReleaseInfo(githubOTA);
    if (releaseInfo.hasError)
    {
        refuse(502, releaseInfo.errorMsg);
        return;
    }
    const OtaAssetOption* asset =
        otaFindAssetOption(releaseInfo.options, releaseInfo.optionCount, assetUrl.c_str(), expectedSize);
    if (asset == nullptr)
    {
        refuse(409, "Not in the latest release for this board, check for updates again");
        return;
    }

    // Download, verify and install
    const bool success = githubOTA->downloadAndInstall(*asset, githubOtaProgressCallback);

    if (success)
    {
        server->send(200, "application/json", "{\"success\":true,\"message\":\"Rebooting...\"}");

        logTimestamp();
        Serial.println("Update successful, rebooting in 10 seconds...");

        delay(10000);
        ESP.restart();
    }
    else
    {
        refuse(500, githubOTA->getLastError());
    }
}

void ConfigWebServer::handleDemo()
{
    server->send(200, "text/html", buildDemoPage());
}

void ConfigWebServer::handleStartDemo()
{
    // Parse JSON request body
    String body = server->arg("plain");

    // Simple JSON parsing for departures array
    Departure demoDepartures[3];
    int demoCount = 0;

    // Extract departure data from JSON (manual parsing for simplicity)
    for (int i = 0; i < 3; i++)
    {
        // Find "line":"<value>" pattern
        String lineKey = "\"line\":\"";
        int lineStart = body.indexOf(lineKey, 0);
        if (lineStart < 0) break;
        lineStart += lineKey.length();
        int lineEnd = body.indexOf("\"", lineStart);
        String lineValue = body.substring(lineStart, lineEnd);

        // Find "destination":"<value>" pattern
        String destKey = "\"destination\":\"";
        int destStart = body.indexOf(destKey, lineEnd);
        if (destStart < 0) break;
        destStart += destKey.length();
        int destEnd = body.indexOf("\"", destStart);
        String destValue = body.substring(destStart, destEnd);

        // Find "eta":<value> pattern
        String etaKey = "\"eta\":";
        int etaStart = body.indexOf(etaKey, destEnd);
        if (etaStart < 0) break;
        etaStart += etaKey.length();
        int etaEnd = body.indexOf(",", etaStart);
        if (etaEnd < 0) etaEnd = body.indexOf("}", etaStart);
        String etaValue = body.substring(etaStart, etaEnd);

        // Find "platform":"<value>" pattern (optional)
        String platformKey = "\"platform\":\"";
        int platformStart = body.indexOf(platformKey, etaEnd);
        String platformValue = "";
        int lastFieldEnd = etaEnd;
        if (platformStart >= 0)
        {
            platformStart += platformKey.length();
            int platformEnd = body.indexOf("\"", platformStart);
            platformValue = body.substring(platformStart, platformEnd);
            lastFieldEnd = platformEnd;
        }

        // Find "hasAC":<value> pattern
        String acKey = "\"hasAC\":";
        int acStart = body.indexOf(acKey, lastFieldEnd);
        bool hasAC = false;
        if (acStart >= 0)
        {
            acStart += acKey.length();
            int acEnd = body.indexOf(",", acStart);
            if (acEnd < 0) acEnd = body.indexOf("}", acStart);
            String acValue = body.substring(acStart, acEnd);
            hasAC = acValue.indexOf("true") >= 0;
        }

        // Find "secondEta":<value> pattern (optional, -1 = none)
        int secondEta = -1;
        String secondEtaKey = "\"secondEta\":";
        int secondEtaStart = body.indexOf(secondEtaKey, lastFieldEnd);
        if (secondEtaStart >= 0)
        {
            secondEtaStart += secondEtaKey.length();
            int secondEtaEnd = body.indexOf(",", secondEtaStart);
            if (secondEtaEnd < 0) secondEtaEnd = body.indexOf("}", secondEtaStart);
            String secondEtaValue = body.substring(secondEtaStart, secondEtaEnd);
            secondEta = secondEtaValue.toInt();
            // toInt returns 0 for non-numeric; distinguish from actual 0
            if (secondEta == 0 && secondEtaValue.indexOf("-1") >= 0)
                secondEta = -1;
        }

        // Copy to departure structure
        strlcpy(demoDepartures[demoCount].line, lineValue.c_str(), sizeof(demoDepartures[demoCount].line));
        strlcpy(demoDepartures[demoCount].destination, destValue.c_str(), sizeof(demoDepartures[demoCount].destination));
        demoDepartures[demoCount].eta = etaValue.toInt();
        strlcpy(demoDepartures[demoCount].platform, platformValue.c_str(), sizeof(demoDepartures[demoCount].platform));
        demoDepartures[demoCount].hasAC = hasAC;
        demoDepartures[demoCount].isDelayed = false;
        demoDepartures[demoCount].delayMinutes = 0;
        demoDepartures[demoCount].departureTime = 0;
        demoDepartures[demoCount].secondEta = secondEta;
        demoDepartures[demoCount].secondDepartureTime = 0;

        demoCount++;

        // Move search position forward for next departure
        body = body.substring(etaEnd + 1);
    }

    if (demoCount == 0)
    {
        server->send(400, "application/json", "{\"success\":false,\"error\":\"No departure data found\"}");
        return;
    }

    // Call callback to activate demo mode
    if (onDemoStartCallback != nullptr)
    {
        onDemoStartCallback(demoDepartures, demoCount);
    }

    // Show demo on display immediately
    if (displayManager != nullptr)
    {
        displayManager->drawDemo(demoDepartures, demoCount, "Demo Mode");
    }

    logTimestamp();
    Serial.print("Demo mode started with ");
    Serial.print(demoCount);
    Serial.println(" departures");

    server->send(200, "application/json", "{\"success\":true,\"message\":\"Demo mode activated\"}");
}

void ConfigWebServer::handleStopDemo()
{
    // Call callback to deactivate demo mode
    if (onDemoStopCallback != nullptr)
    {
        onDemoStopCallback();
    }

    logTimestamp();
    Serial.println("Demo mode stopped");

    server->sendHeader("Location", "/");
    server->send(302, "text/plain", "");
}

void ConfigWebServer::handleInfoText()
{
    server->send(200, "text/html", buildInfoTextPage());
}

void ConfigWebServer::handleSetInfoText()
{
    String body = server->arg("plain");

    // Infotext is at most 512 bytes (MAX_INFOTEXT_LEN); 768 covers the value
    // copy plus object/key overhead with headroom.
    StaticJsonDocument<768> doc;
    DeserializationError error = deserializeJson(doc, body);
    if (error)
    {
        server->send(400, "application/json", "{\"success\":false,\"error\":\"Invalid JSON\"}");
        return;
    }

    // Null when "text" is absent or not a string
    const char* text = doc["text"];
    if (text == nullptr)
    {
        server->send(400, "application/json", "{\"success\":false,\"error\":\"Missing text field\"}");
        return;
    }

    if (displayManager != nullptr)
    {
        displayManager->setInfoTextManual(text);
    }

    logTimestamp();
    Serial.print("Infotext set: ");
    Serial.println(text);

    server->send(200, "application/json", "{\"success\":true}");
}

void ConfigWebServer::handleClearInfoText()
{
    if (displayManager != nullptr)
    {
        displayManager->clearInfoText();
    }

    logTimestamp();
    Serial.println("Infotext cleared");

    server->send(200, "application/json", "{\"success\":true}");
}

void ConfigWebServer::handleCurrentInfoText()
{
    bool active = (displayManager != nullptr && displayManager->isInfoTextActive());

    StaticJsonDocument<768> doc;
    doc["active"] = active;
    doc["manual"] = active && displayManager->isInfoTextManual();
    doc["text"] = active ? displayManager->getInfoTextRaw() : "";

    // serializeJson escapes the full JSON character set (quotes, backslashes,
    // control chars); String output grows as needed, so no truncation.
    String response;
    serializeJson(doc, response);
    server->send(200, "application/json", response);
}

void ConfigWebServer::handleRestMode()
{
    // Block in AP mode
    if (apModeActive)
    {
        server->send(403, "application/json", "{\"success\":false,\"error\":\"Rest mode control not available in AP mode\"}");
        return;
    }

    // Parse JSON request body: {"enabled": true/false}
    String body = server->arg("plain");

    // Simple JSON parsing for "enabled" field
    bool enabled = false;
    int enabledStart = body.indexOf("\"enabled\":");
    if (enabledStart >= 0)
    {
        enabledStart += 10; // Length of "\"enabled\":"
        // Skip whitespace
        while (enabledStart < (int)body.length() && (body[enabledStart] == ' ' || body[enabledStart] == '\t'))
        {
            enabledStart++;
        }
        enabled = body.substring(enabledStart, enabledStart + 4) == "true";
    }
    else
    {
        server->send(400, "application/json", "{\"success\":false,\"error\":\"Missing 'enabled' field\"}");
        return;
    }

    // Call callback to control rest mode
    if (onRestModeCallback != nullptr)
    {
        onRestModeCallback(enabled);
    }

    logTimestamp();
    Serial.print("Rest mode ");
    Serial.println(enabled ? "enabled via REST API" : "disabled via REST API");

    String response = "{\"success\":true,\"restMode\":";
    response += enabled ? "true" : "false";
    response += "}";
    server->send(200, "application/json", response);
}

// ============================================================================
// Ticker Mode Handlers
// ============================================================================

void ConfigWebServer::handleTicker()
{
    if (currentConfig == nullptr)
    {
        server->send(500, "text/plain", "Server not initialized");
        return;
    }

    server->send(200, "text/html", buildTickerPage(
        tickerModeActive,
        currentConfig->tickerSymbol,
        currentConfig->tickerInterval,
        currentConfig->tickerRefreshInterval,
        currentConfig->tickerApiKey[0] != '\0'
    ));
}

void ConfigWebServer::handleStartTicker()
{
    if (currentConfig == nullptr)
    {
        server->send(500, "application/json", "{\"success\":false,\"error\":\"Server not initialized\"}");
        return;
    }

    // Parse form data and save to config
    Config& newConfig = workingCopy(*currentConfig);

    if (server->hasArg("ticker_symbol"))
    {
        strlcpy(newConfig.tickerSymbol, server->arg("ticker_symbol").c_str(), sizeof(newConfig.tickerSymbol));
    }

    if (server->hasArg("ticker_interval"))
    {
        String interval = server->arg("ticker_interval");
        if (interval == "1h" || interval == "4h" || interval == "1day")
        {
            strlcpy(newConfig.tickerInterval, interval.c_str(), sizeof(newConfig.tickerInterval));
        }
    }

    if (server->hasArg("ticker_api_key") && server->arg("ticker_api_key").length() > 0)
    {
        strlcpy(newConfig.tickerApiKey, server->arg("ticker_api_key").c_str(), sizeof(newConfig.tickerApiKey));
    }

    if (server->hasArg("ticker_refresh"))
    {
        newConfig.tickerRefreshInterval = server->arg("ticker_refresh").toInt();
    }

    // Validate API key is present
    if (newConfig.tickerApiKey[0] == '\0')
    {
        server->send(400, "application/json", "{\"success\":false,\"error\":\"API key is required\"}");
        return;
    }

    // Enable and persist
    newConfig.tickerEnabled = true;
    newConfig.configured = true;

    // This path writes config DIRECTLY (see the note below), so it needs its own
    // clamp -- it never passes through handleSave().
    configClamp(newConfig);

    // Update global config
    // Note: onSaveCallback would restart if WiFi changed, so we save directly here
    xSemaphoreTake(configMutex, portMAX_DELAY);
    *const_cast<Config*>(currentConfig) = newConfig;
    xSemaphoreGive(configMutex);
    saveConfig(newConfig);

    // Activate ticker via callback
    if (onTickerStartCallback != nullptr)
    {
        onTickerStartCallback();
    }

    logTimestamp();
    Serial.print("Ticker started: ");
    Serial.println(newConfig.tickerSymbol);

    server->send(200, "application/json", "{\"success\":true,\"message\":\"Ticker mode activated\"}");
}

void ConfigWebServer::handleStopTicker()
{
    if (onTickerStopCallback != nullptr)
    {
        onTickerStopCallback();
    }

    logTimestamp();
    Serial.println("Ticker mode stopped");

    server->sendHeader("Location", "/");
    server->send(302, "text/plain", "");
}

void ConfigWebServer::handleTickerMode()
{
    // Block in AP mode
    if (apModeActive)
    {
        server->send(403, "application/json", "{\"success\":false,\"error\":\"Ticker mode not available in AP mode\"}");
        return;
    }

    // Parse JSON request body: {"enabled": true/false}
    String body = server->arg("plain");

    bool enabled = false;
    int enabledStart = body.indexOf("\"enabled\":");
    if (enabledStart >= 0)
    {
        enabledStart += 10;
        while (enabledStart < (int)body.length() && (body[enabledStart] == ' ' || body[enabledStart] == '\t'))
        {
            enabledStart++;
        }
        enabled = body.substring(enabledStart, enabledStart + 4) == "true";
    }
    else
    {
        server->send(400, "application/json", "{\"success\":false,\"error\":\"Missing 'enabled' field\"}");
        return;
    }

    if (onTickerModeCallback != nullptr)
    {
        onTickerModeCallback(enabled);
    }

    logTimestamp();
    Serial.print("Ticker mode ");
    Serial.println(enabled ? "enabled via REST API" : "disabled via REST API");

    String response = "{\"success\":true,\"tickerMode\":";
    response += enabled ? "true" : "false";
    response += "}";
    server->send(200, "application/json", response);
}

// ============================================================================
// Departure Data Viewer
// ============================================================================

// Global departure cache + apiDataMutex are declared in core/AppState.h
// (protected by apiDataMutex).

void ConfigWebServer::handleDepartures()
{
    // Acquire mutex to safely snapshot departure data
    Departure localDeps[MAX_DEPARTURES];
    int localCount = 0;

    if (apiDataMutex != NULL && xSemaphoreTake(apiDataMutex, pdMS_TO_TICKS(100)))
    {
        localCount = departureCount;
        for (int i = 0; i < localCount && i < MAX_DEPARTURES; i++)
        {
            localDeps[i] = departures[i];
        }
        xSemaphoreGive(apiDataMutex);
    }

    server->send(200, "text/html", buildDeparturesPage(localDeps, localCount));
}

void ConfigWebServer::handleDeparturesData()
{
    // Acquire mutex to safely snapshot departure data
    Departure localDeps[MAX_DEPARTURES];
    int localCount = 0;

    if (apiDataMutex != NULL && xSemaphoreTake(apiDataMutex, pdMS_TO_TICKS(100)))
    {
        localCount = departureCount;
        for (int i = 0; i < localCount && i < MAX_DEPARTURES; i++)
        {
            localDeps[i] = departures[i];
        }
        xSemaphoreGive(apiDataMutex);
    }

    server->send(200, "application/json", buildDeparturesJson(localDeps, localCount));
}
