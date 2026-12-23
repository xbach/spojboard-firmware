#ifndef OTA_VERIFY_H
#define OTA_VERIFY_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

// ============================================================================
// Checks a firmware download has to pass before it is installed.
//
// Free of Arduino and network headers so every rule is tested on the desktop
// (test/test_otaverify). Each function fails closed: anything it cannot parse
// is a refusal, never a pass.
// ============================================================================

static constexpr size_t OTA_SHA256_LEN = 32;

/**
 * True only for an asset of this project's own GitHub releases:
 *
 *     https://github.com/xbach/spojboard-firmware/releases/download/r<n>/<file>
 *
 * The file name is limited to [A-Za-z0-9._-], so an accepted URL has no query,
 * fragment, escape sequence or further path segment to reinterpret.
 */
bool otaAssetUrlAllowed(const char* url);

/**
 * True for a URL a download may be redirected to: https on the default port,
 * with a plain host name.
 *
 * The host itself is deliberately NOT pinned. GitHub has already moved its
 * release storage between host names, and a pinned one would strand every
 * device in the field at the next move. The connection is still certificate
 * checked, and the SHA-256 digest decides whether the bytes are installed.
 */
bool otaRedirectUrlAllowed(const char* url);

/**
 * Parse the `digest` field of a GitHub release asset, "sha256:<64 hex>".
 * @return false for null, another algorithm, or any other length or character
 */
bool otaParseSha256Digest(const char* digest, uint8_t out[OTA_SHA256_LEN]);

bool otaDigestMatches(const uint8_t expected[OTA_SHA256_LEN], const uint8_t actual[OTA_SHA256_LEN]);

/** A certificate validity bound, UTC, in the shape mbedTLS stores it. */
struct OtaCertTime
{
    int year; // full year, e.g. 2026
    int mon;  // 1-12
    int day;
    int hour;
    int min;
    int sec;
};

/** True when nowUtc lies within [notBefore, notAfter]. */
bool otaCertDatesValid(const OtaCertTime& notBefore, const OtaCertTime& notAfter, const struct tm& nowUtc);

#endif // OTA_VERIFY_H
