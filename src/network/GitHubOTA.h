#ifndef GITHUBOTA_H
#define GITHUBOTA_H

#include <Arduino.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "OTAUpdateManager.h"
#include "OtaAssetSelect.h"
#include "../utils/HttpUtils.h"

// ============================================================================
// GitHub OTA Update Manager
// ============================================================================

/**
 * Handles checking for firmware updates from GitHub releases and downloading them.
 * Integrates with OTAUpdateManager for the actual flashing process.
 */
class GitHubOTA
{
  public:
    // Most geometry builds a single release could plausibly carry for ONE board.
    static constexpr int MAX_ASSET_OPTIONS = 6;

    // The selection policy lives in OtaAssetSelect so it can be tested off the
    // device (test_otaselect). This alias keeps every existing call site.
    using AssetOption = OtaAssetOption;

    struct ReleaseInfo
    {
        bool available; // Is update available?
        bool hasError; // API error occurred?
        char errorMsg[128]; // Error message
        int releaseNumber; // Numeric release (e.g., 1, 2, 3)
        char tagName[32]; // Tag name (e.g., "r1", "r2")
        char releaseName[64]; // Human-readable name (e.g., "Release 1")
        char releaseNotes[512]; // Truncated release body

        // Every asset in the release built for THIS board, bare and geometry
        // builds alike. A release with no geometry builds yields exactly one
        // option and the UI installs it directly; a release with geometry
        // builds yields several and the user picks, because an r9 binary is
        // geometry-agnostic (panelRows is runtime config) and must not choose
        // on their behalf.
        AssetOption options[MAX_ASSET_OPTIONS];
        int optionCount;

        // Convenience view of options[0] so existing single-asset callers and
        // the JSON builder keep working when there is nothing to choose.
        char assetUrl[256]; // Download URL for .bin file
        char assetName[64]; // Filename
        size_t assetSize; // File size in bytes
    };

    // Progress callback type (progress bytes, total bytes)
    typedef void (*ProgressCallback)(size_t progress, size_t total);

    GitHubOTA();
    ~GitHubOTA();

    /**
     * Check GitHub for latest release
     * Compares current FIRMWARE_RELEASE with GitHub tag
     * @param currentRelease Current firmware release number string
     * @return ReleaseInfo with update availability and details
     */
    // Fills `out` rather than returning by value: ReleaseInfo is ~3KB with the
    // options array, and this is called from the loop task, whose 8KB stack
    // already carries WebServer's frames. A returned temporary plus the
    // caller's copy would be the larger half of that budget. Callers should
    // keep their ReleaseInfo static (.bss is the abundant resource here).
    void checkForUpdate(const char* currentRelease, ReleaseInfo& out);

    /**
     * Download a release asset, verify its SHA-256 digest and install it.
     * On any failure the running firmware stays the one that boots.
     * @param asset An option filled by checkForUpdate(). Its size and digest must
     *              come from there, never from the HTTP request being served.
     * @param onProgress Progress callback (bytes downloaded, total bytes)
     * @return true if the update is verified and installed, else see getLastError()
     */
    bool downloadAndInstall(const AssetOption& asset, ProgressCallback onProgress);

    /** Why the last downloadAndInstall() failed, "" if it did not. */
    const char* getLastError() const
    {
        return lastError;
    }

  private:
    // The GitHub release payload is parsed through an ArduinoJson Filter that
    // keeps only the seven fields actually read. Measured on real payloads: an
    // unfiltered doc grows ~1,248 bytes per asset (8KB overflows at FOUR assets
    // and r8's own 2-asset release already used 6,772 of 8,192); filtered it
    // grows ~256 bytes per asset, so 12KB covers 16 assets plus a 4KB changelog
    // with room to spare. This is what stops the asset count from ever being
    // able to break update checks again.
    static constexpr int JSON_BUFFER_SIZE = 12288;
    // Cap on the raw response we buffer before parsing. `http.getString()` had
    // no cap at all, so the whole payload landed on the heap at whatever size
    // GitHub sent.
    static constexpr size_t JSON_READ_CAP = 32768;
    static constexpr uint32_t HTTP_TIMEOUT_MS = 30000; // 30 seconds for downloads
    static constexpr uint32_t CLOCK_WAIT_MS = 10000;
    static constexpr int MAX_REDIRECTS = 5;
    static constexpr const char* GITHUB_API_URL =
        "https://api.github.com/repos/xbach/spojboard-firmware/releases/latest";

    /**
     * Parse release number from tag name (e.g., "r1" -> 1)
     * @param tagName GitHub tag name
     * @return Release number or -1 if invalid
     */
    int parseReleaseNumber(const char* tagName);

    /**
     * Collect every .bin asset in the release built for this board.
     * Geometry builds are listed before bare ones, so the default offered is
     * the most specific available.
     * @param doc ArduinoJson document with release data
     * @param out Output array
     * @param maxOptions Capacity of `out`
     * @return number of options written
     */
    int collectAssetOptions(JsonDocument& doc, AssetOption* out, int maxOptions);

    /**
     * Validate firmware filename format
     * @param filename Filename to check (e.g., "spojboard-matrixportal_s3-r2-a1b2c3d4.bin")
     * @return true if format is valid
     */
    bool validateFirmwareFilename(const char* filename);

    // Open the asset, following redirects. On success http holds a 200 response.
    bool openAsset(HTTPClient& http, SecureApiClient& client, const char* assetUrl);

    // Write the response body to flash and compare its SHA-256 with the asset's.
    bool streamToFlash(HTTPClient& http, const AssetOption& asset, ProgressCallback onProgress);

    // Record and log a download error. Always returns false.
    bool failDownload(const char* msg);
    char lastError[96];

    /**
     * Set error message
     * @param msg Error message to set
     */
    void setError(ReleaseInfo& info, const char* msg);
};

#endif // GITHUBOTA_H
