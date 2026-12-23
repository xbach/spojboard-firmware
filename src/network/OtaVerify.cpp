#include "OtaVerify.h"

#include <string.h>

namespace
{
constexpr char ASSET_URL_PREFIX[] = "https://github.com/xbach/spojboard-firmware/releases/download/";
constexpr char DIGEST_PREFIX[] = "sha256:";
constexpr char HTTPS_PREFIX[] = "https://";

bool isDecimal(char c)
{
    return c >= '0' && c <= '9';
}

bool isAsciiAlnum(char c)
{
    return isDecimal(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

int hexValue(char c)
{
    if (isDecimal(c))
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// <0, 0 or >0, like strcmp.
int compareTime(const OtaCertTime& a, const OtaCertTime& b)
{
    const int lhs[] = {a.year, a.mon, a.day, a.hour, a.min, a.sec};
    const int rhs[] = {b.year, b.mon, b.day, b.hour, b.min, b.sec};
    for (size_t i = 0; i < sizeof(lhs) / sizeof(lhs[0]); i++)
    {
        if (lhs[i] != rhs[i])
            return lhs[i] < rhs[i] ? -1 : 1;
    }
    return 0;
}
} // namespace

bool otaAssetUrlAllowed(const char* url)
{
    const size_t prefixLen = sizeof(ASSET_URL_PREFIX) - 1;
    if (!url || strncmp(url, ASSET_URL_PREFIX, prefixLen) != 0)
        return false;

    const char* p = url + prefixLen;

    // Tag: r<digits>/
    if (*p++ != 'r' || !isDecimal(*p))
        return false;
    while (isDecimal(*p))
        p++;
    if (*p++ != '/')
        return false;

    // File name: starts with a letter or digit, so "." and ".." cannot occur.
    if (!isAsciiAlnum(*p))
        return false;
    for (; *p; p++)
    {
        if (!isAsciiAlnum(*p) && *p != '.' && *p != '_' && *p != '-')
            return false;
    }
    return true;
}

bool otaRedirectUrlAllowed(const char* url)
{
    const size_t prefixLen = sizeof(HTTPS_PREFIX) - 1;
    if (!url || strncmp(url, HTTPS_PREFIX, prefixLen) != 0)
        return false;

    // Host: letters, digits, dots and dashes up to the first slash. That rules
    // out a user name, a port and an IPv6 literal.
    const char* p = url + prefixLen;
    if (!isAsciiAlnum(*p))
        return false;
    while (isAsciiAlnum(*p) || *p == '.' || *p == '-')
        p++;
    if (*p != '/')
        return false;

    for (; *p; p++)
    {
        if (*p <= ' ' || *p > '~')
            return false;
    }
    return true;
}

bool otaParseSha256Digest(const char* digest, uint8_t out[OTA_SHA256_LEN])
{
    const size_t prefixLen = sizeof(DIGEST_PREFIX) - 1;
    if (!digest || strncmp(digest, DIGEST_PREFIX, prefixLen) != 0)
        return false;

    const char* hex = digest + prefixLen;
    if (strlen(hex) != OTA_SHA256_LEN * 2)
        return false;

    for (size_t i = 0; i < OTA_SHA256_LEN; i++)
    {
        const int hi = hexValue(hex[i * 2]);
        const int lo = hexValue(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0)
            return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

bool otaDigestMatches(const uint8_t expected[OTA_SHA256_LEN], const uint8_t actual[OTA_SHA256_LEN])
{
    return memcmp(expected, actual, OTA_SHA256_LEN) == 0;
}

bool otaCertDatesValid(const OtaCertTime& notBefore, const OtaCertTime& notAfter, const struct tm& nowUtc)
{
    const OtaCertTime now = {nowUtc.tm_year + 1900, nowUtc.tm_mon + 1, nowUtc.tm_mday,
                             nowUtc.tm_hour,        nowUtc.tm_min,     nowUtc.tm_sec};
    return compareTime(notBefore, now) <= 0 && compareTime(now, notAfter) <= 0;
}
