#include "GitHubOTA.h"
#include "../config/AppConfig.h"
#include "../utils/Logger.h"
#include "../utils/HttpUtils.h"
#include "../utils/TimeUtils.h"
#include "OtaAssetName.h"
#include "OtaVerify.h"
#include <Update.h>
#include <WiFi.h>
#include <mbedtls/sha256.h>
#include <memory>
#include <new>

GitHubOTA::GitHubOTA()
{
    lastError[0] = '\0';
}

GitHubOTA::~GitHubOTA() {}

void GitHubOTA::setError(ReleaseInfo& info, const char* msg)
{
    info.hasError = true;
    strlcpy(info.errorMsg, msg, sizeof(info.errorMsg));
}

int GitHubOTA::parseReleaseNumber(const char* tagName)
{
    // Expected format: "r1", "r2", "r10", etc.
    if (!tagName || tagName[0] != 'r')
    {
        return -1;
    }

    // Parse the number after 'r'
    int releaseNum = atoi(tagName + 1);
    if (releaseNum <= 0)
    {
        return -1;
    }

    return releaseNum;
}

bool GitHubOTA::validateFirmwareFilename(const char* filename)
{
    // Expected formats:
    // New: spojboard-{variant}-r{number}-{8hex}.bin (e.g., spojboard-matrixportal_s3-r4-a1b2c3d4.bin)
    // Old: spojboard-r{number}-{8hex}.bin (e.g., spojboard-r4-1bc62fce.bin) - backward compatibility

    if (!filename)
    {
        return false;
    }

    // Check prefix
    if (strncmp(filename, "spojboard-", 10) != 0)
    {
        return false;
    }

    // Check .bin extension
    size_t len = strlen(filename);
    if (len < 20 || strcmp(filename + len - 4, ".bin") != 0)
    {
        return false;
    }

    // New format: spojboard-<board>-[<display>-]r<n>-<id>.bin
    //
    // ANY geometry for THIS board is accepted here, deliberately. Installing a
    // different geometry build is a supported action -- it is how a user moves
    // a board to a different panel arrangement -- so the user's explicit choice
    // is not second-guessed at download time. Installing another BOARD's build
    // is never supported and is what this gate exists to stop.
    OtaAssetInfo info = otaClassifyAsset(filename, VARIANT_NAME);
    if (info.match == OtaAssetMatch::Bare || info.match == OtaAssetMatch::Display)
    {
        return true;
    }

    // Couldn't extract variant - check if it's old format (spojboard-r{num}-{hash}.bin)
    // Old releases didn't have variant names, assume they're for matrixportal_s3 (original hardware)
    const char* afterPrefix = filename + 10; // Skip "spojboard-"
    if (afterPrefix[0] == 'r' && afterPrefix[1] >= '0' && afterPrefix[1] <= '9')
    {
        // Old format detected (starts with "r" immediately after "spojboard-")
        // Only accept for matrixportal_s3 (backward compatibility)
        if (strcmp(VARIANT_NAME, "matrixportal_s3") == 0)
        {
            logTimestamp();
            Serial.println("Old firmware format detected (no variant name). Assuming matrixportal_s3.");
            return true;
        }
        else
        {
            logTimestamp();
            Serial.println("Old firmware format (no variant) not compatible with this hardware.");
            return false;
        }
    }

    // Invalid format
    return false;
}

int GitHubOTA::collectAssetOptions(JsonDocument& doc, AssetOption* out, int maxOptions)
{
    // Policy lives in OtaAssetSelect, where it is testable off-device
    // (test_otaselect). Keeping it there rather than here is what makes the
    // "which assets is this board offered, in what order" question answerable
    // without flashing anything.
    const int count = otaCollectAssetOptions(doc, VARIANT_NAME, out, maxOptions);

    logTimestamp();
    Serial.print("Assets for ");
    Serial.print(VARIANT_NAME);
    Serial.print(": ");
    Serial.println(count);

    return count;
}

void GitHubOTA::checkForUpdate(const char* currentRelease, ReleaseInfo& out)
{
    ReleaseInfo& result = out;

    // memset, NOT `result = ReleaseInfo{}`. That assignment materialises a
    // ~3.1KB temporary on the caller's stack -- this runs on the loop task,
    // whose 8KB is already carrying WebServer's frames, which is the whole
    // reason this function takes an out-parameter instead of returning one.
    memset(&result, 0, sizeof(result));
    result.available = false;
    result.hasError = false;

    // Validate input
    if (!currentRelease || strlen(currentRelease) == 0)
    {
        setError(result, "Invalid current release");
        return;
    }

    // Parse current release number
    int currentReleaseNum = atoi(currentRelease);
    if (currentReleaseNum <= 0)
    {
        setError(result, "Invalid current release number");
        return;
    }

    logTimestamp();
    Serial.println("Checking for updates from GitHub...");

    // Certificate dates mean nothing to an unset clock. Without NTP there is no
    // update; the running firmware stays and departures are unaffected.
    if (!waitForClock(CLOCK_WAIT_MS))
    {
        setError(result, "Clock not set yet (no NTP), try again later");
        return;
    }

    // Make HTTP request to GitHub API
    SecureApiClient client; // before http: ~HTTPClient still uses it
    client.requireValidDates();
    HTTPClient http;
    http.begin(client, GITHUB_API_URL);
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.addHeader("Accept", "application/vnd.github.v3+json");

    int httpCode = http.GET();
    logMemory("github_check");

    if (httpCode != HTTP_CODE_OK)
    {
        logTimestamp();
        Serial.print("GitHub API Error: HTTP ");
        Serial.println(httpCode);

        char errorMsg[64];
        if (httpCode < 0)
        {
            snprintf(errorMsg, sizeof(errorMsg), "No verified connection to GitHub (%d)", httpCode);
        }
        else if (httpCode == 404)
        {
            snprintf(errorMsg, sizeof(errorMsg), "No releases found");
        }
        else if (httpCode == 403)
        {
            snprintf(errorMsg, sizeof(errorMsg), "GitHub API access denied");
        }
        else if (httpCode == 429)
        {
            snprintf(errorMsg, sizeof(errorMsg), "Rate limit exceeded, try later");
        }
        else
        {
            snprintf(errorMsg, sizeof(errorMsg), "GitHub API error: %d", httpCode);
        }

        setError(result, errorMsg);
        http.end();
        return;
    }

    // Read with a cap (getString() had none) and parse through a filter that
    // keeps only the fields below. Without the filter the document grows with
    // every asset a release carries and silently starts returning NoMemory --
    // measured at four assets against the old 8KB buffer.
    const int contentLength = http.getSize();
    String payload = readHttpResponse(http, JSON_READ_CAP);
    http.end();

    // A short read and a malformed body both surface from deserializeJson as a
    // generic parse failure, which sends you looking at the JSON when the real
    // problem is transport. Separate them here while the evidence still exists.
    if (payload.length() >= JSON_READ_CAP)
    {
        logTimestamp();
        Serial.print("GitHub release payload exceeded ");
        Serial.print((unsigned)JSON_READ_CAP);
        Serial.println(" bytes and was truncated");
        setError(result, "Release payload too large");
        return;
    }
    if (contentLength > 0 && payload.length() < (size_t)contentLength)
    {
        logTimestamp();
        Serial.print("Short read from GitHub: got ");
        Serial.print(payload.length());
        Serial.print(" of ");
        Serial.println(contentLength);
        setError(result, "Incomplete response from GitHub");
        return;
    }

    // Sized with margin and checked, because a filter document that overflows
    // does so SILENTLY: it simply drops its last keys, and the fields it drops
    // then read back as null from every asset. At 192 bytes this dropped
    // browser_download_url and size -- the two fields findBinaryAsset requires
    // -- which presents as "no firmware for this hardware", not as a parse
    // error. 256 is the measured requirement on a 64-bit host; slots are
    // smaller on the ESP32, so this is generous on purpose.
    StaticJsonDocument<512> filter;
    otaBuildReleaseFilter(filter);

    if (filter.overflowed())
    {
        logTimestamp();
        Serial.println("FATAL: OTA filter document overflowed - update check cannot be trusted");
        setError(result, "Internal filter error");
        return;
    }

    DynamicJsonDocument doc(JSON_BUFFER_SIZE);
    DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));

    if (error)
    {
        logTimestamp();
        Serial.print("JSON Parse Error: ");
        Serial.println(error.c_str());
        setError(result, "Failed to parse GitHub response");
        return;
    }

    // Extract tag name
    const char* tagName = doc["tag_name"];
    if (!tagName)
    {
        setError(result, "No tag_name in release");
        return;
    }

    // Parse release number from tag
    int githubReleaseNum = parseReleaseNumber(tagName);
    if (githubReleaseNum < 0)
    {
        logTimestamp();
        Serial.print("Invalid tag format: ");
        Serial.println(tagName);
        setError(result, "Invalid release tag format");
        return;
    }

    // Store tag name
    strlcpy(result.tagName, tagName, sizeof(result.tagName));
    result.releaseNumber = githubReleaseNum;

    // Extract release name
    const char* releaseName = doc["name"];
    if (releaseName)
    {
        strlcpy(result.releaseName, releaseName, sizeof(result.releaseName));
    }
    else
    {
        snprintf(result.releaseName, sizeof(result.releaseName), "Release %d", githubReleaseNum);
    }

    // Extract and truncate release notes
    const char* body = doc["body"];
    if (body)
    {
        strlcpy(result.releaseNotes, body, sizeof(result.releaseNotes));
    }
    else
    {
        strcpy(result.releaseNotes, "No release notes available.");
    }

    // Find .bin asset
    result.optionCount = collectAssetOptions(doc, result.options, MAX_ASSET_OPTIONS);
    if (result.optionCount == 0)
    {
        setError(result, "No firmware file found in release");
        return;
    }

    // options[0] is the most specific build available; mirror it into the
    // single-asset fields so callers that do not offer a choice still work.
    strlcpy(result.assetUrl, result.options[0].url, sizeof(result.assetUrl));
    strlcpy(result.assetName, result.options[0].name, sizeof(result.assetName));
    result.assetSize = result.options[0].size;

    // Compare versions
    if (githubReleaseNum > currentReleaseNum)
    {
        result.available = true;
        logTimestamp();
        Serial.print("Update available: ");
        Serial.print(result.releaseName);
        Serial.print(" (");
        Serial.print(result.assetName);
        Serial.println(")");
    }
    else
    {
        logTimestamp();
        Serial.println("Already up to date");
    }

    return;
}

bool GitHubOTA::failDownload(const char* msg)
{
    strlcpy(lastError, msg, sizeof(lastError));
    logTimestamp();
    Serial.print("Download Error: ");
    Serial.println(msg);
    return false;
}

bool GitHubOTA::openAsset(HTTPClient& http, SecureApiClient& client, const char* assetUrl)
{
    // Redirects are followed here rather than by HTTPClient, so that each target
    // is checked and gets a fresh, verified connection.
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.setReuse(false);

    String url = assetUrl;
    for (int hop = 0; hop <= MAX_REDIRECTS; hop++)
    {
        if (!http.begin(client, url))
        {
            return failDownload("Invalid download address");
        }
        http.setTimeout(HTTP_TIMEOUT_MS);

        const int httpCode = http.GET();
        if (httpCode == HTTP_CODE_OK)
        {
            return true;
        }

        const bool redirect = httpCode == HTTP_CODE_MOVED_PERMANENTLY || httpCode == HTTP_CODE_FOUND ||
                              httpCode == HTTP_CODE_SEE_OTHER || httpCode == HTTP_CODE_TEMPORARY_REDIRECT ||
                              httpCode == HTTP_CODE_PERMANENT_REDIRECT;
        if (!redirect)
        {
            char msg[64];
            snprintf(msg, sizeof(msg),
                     httpCode < 0 ? "No verified connection to the download server (%d)" : "Download server error: %d",
                     httpCode);
            return failDownload(msg);
        }

        url = http.getLocation();
        http.end();
        client.stop();

        if (!otaRedirectUrlAllowed(url.c_str()))
        {
            return failDownload("Download was redirected to an unsupported address");
        }
    }
    return failDownload("Too many redirects");
}

bool GitHubOTA::streamToFlash(HTTPClient& http, const AssetOption& asset, ProgressCallback onProgress)
{
    WiFiClient* stream = http.getStreamPtr();
    // Heap, not stack: the TLS reads below run on the loop task's 8KB.
    constexpr size_t CHUNK = 1024;
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[CHUNK]);
    if (!stream || !buffer)
    {
        return failDownload("Not enough memory for the download");
    }

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    bool hashOk = mbedtls_sha256_starts(&sha, 0) == 0;

    const size_t progressStep = max(asset.size / 100, (size_t)10240); // 1%, at least 10KB
    size_t written = 0;
    size_t lastProgress = 0;
    uint32_t lastData = millis();
    bool writeOk = true;

    while (hashOk && writeOk && written < asset.size && http.connected() && millis() - lastData < HTTP_TIMEOUT_MS)
    {
        const size_t available = stream->available();
        if (available == 0)
        {
            delay(1);
            continue;
        }

        const size_t bytesRead = stream->readBytes(buffer.get(), min(min(CHUNK, available), asset.size - written));
        if (bytesRead == 0)
        {
            delay(1);
            continue;
        }
        lastData = millis();

        hashOk = mbedtls_sha256_update(&sha, buffer.get(), bytesRead) == 0;
        writeOk = Update.write(buffer.get(), bytesRead) == bytesRead;
        written += bytesRead;

        if (onProgress && (written - lastProgress >= progressStep || written == asset.size))
        {
            onProgress(written, asset.size);
            lastProgress = written;
        }
        delay(1); // Yield to watchdog
    }

    uint8_t actual[OTA_SHA256_LEN] = {};
    hashOk = hashOk && mbedtls_sha256_finish(&sha, actual) == 0;
    mbedtls_sha256_free(&sha);

    if (!writeOk)
    {
        Update.printError(Serial);
        return failDownload("Could not write the update to flash");
    }
    if (written != asset.size)
    {
        return failDownload("Download was interrupted");
    }
    if (!hashOk || !otaDigestMatches(asset.sha256, actual))
    {
        return failDownload("Checksum mismatch, update not installed");
    }
    return true;
}

bool GitHubOTA::downloadAndInstall(const AssetOption& asset, ProgressCallback onProgress)
{
    lastError[0] = '\0';

    // Every check that needs no network comes first, and none of them relies on
    // the caller having done it.
    if (!otaAssetUrlAllowed(asset.url))
    {
        return failDownload("Not a SpojBoard release address");
    }
    if (!asset.hasDigest || asset.size == 0)
    {
        return failDownload("This release has no checksum, use the manual upload");
    }

    // It MUST use the same grammar as selection -- checking the raw variant
    // token against VARIANT_NAME here would reject every display-suffixed
    // asset the selector had just legitimately chosen.
    const char* filename = strrchr(asset.url, '/') + 1; // the URL check guarantees a slash
    if (!validateFirmwareFilename(filename))
    {
        logTimestamp();
        Serial.printf("Firmware file %s is not for %s\n", filename, VARIANT_NAME);
        return failDownload("This firmware is for different hardware");
    }

    if (!waitForClock(CLOCK_WAIT_MS))
    {
        return failDownload("Clock not set yet (no NTP), try again later");
    }

    logTimestamp();
    Serial.print("Downloading firmware from: ");
    Serial.println(asset.url);

    SecureApiClient client; // before http: ~HTTPClient still uses it
    client.requireValidDates();
    HTTPClient http;

    if (!openAsset(http, client, asset.url))
    {
        http.end();
        return false;
    }
    if (http.getSize() < 0 || (size_t)http.getSize() != asset.size)
    {
        http.end();
        return failDownload("Download has the wrong size");
    }

    if (!Update.begin(asset.size))
    {
        Update.printError(Serial);
        http.end();
        return failDownload("Could not start the update");
    }

    logMemory("github_download");

    // The image goes to the inactive partition. Only Update.end() makes it the
    // one that boots, so any failure up to there keeps the running firmware.
    const bool verified = streamToFlash(http, asset, onProgress);
    http.end();
    if (!verified)
    {
        Update.abort();
        return false;
    }

    if (!Update.end(true))
    {
        Update.printError(Serial);
        return failDownload("The update was not accepted");
    }

    logTimestamp();
    Serial.println("OTA update verified and installed");
    return true;
}
