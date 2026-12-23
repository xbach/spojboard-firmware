// The checks a firmware download passes before it is installed: where it may
// come from, which SHA-256 it must have, and certificate validity dates.
// Every rule has an accepted and a refused case.
#include <unity.h>
#include <string.h>
#include <string>

#include "../../src/network/OtaVerify.h"
#include "../../src/network/OtaVerify.cpp"

// ---------------------------------------------------------------- asset URL

void test_real_release_assets_are_accepted(void)
{
    // Copied from the live r10 release.
    TEST_ASSERT_TRUE(otaAssetUrlAllowed("https://github.com/xbach/spojboard-firmware/releases/download/r10/"
                                        "spojboard-matrixportal_s3-r10-ee6e0341.bin"));
    TEST_ASSERT_TRUE(otaAssetUrlAllowed("https://github.com/xbach/spojboard-firmware/releases/download/r10/"
                                        "spojboard-esp32_s3_n8r2-r10-ee6e0341.bin"));
}

void test_other_sources_are_refused(void)
{
    const char* const bad[] = {
        "",
        "http://github.com/xbach/spojboard-firmware/releases/download/r10/a.bin",
        "HTTPS://github.com/xbach/spojboard-firmware/releases/download/r10/a.bin",
        "https://example.com/xbach/spojboard-firmware/releases/download/r10/a.bin",
        "https://github.com.example.com/xbach/spojboard-firmware/releases/download/r10/a.bin",
        "https://github.com@example.com/xbach/spojboard-firmware/releases/download/r10/a.bin",
        "https://github.com:444/xbach/spojboard-firmware/releases/download/r10/a.bin",
        "https://github.com/other/spojboard-firmware/releases/download/r10/a.bin",
        "https://github.com/xbach/other-firmware/releases/download/r10/a.bin",
        "https://github.com/xbach/spojboard-firmware-x/releases/download/r10/a.bin",
        "https://github.com/xbach/spojboard-firmware/raw/main/a.bin",
        " https://github.com/xbach/spojboard-firmware/releases/download/r10/a.bin",
    };
    for (const char* url : bad)
    {
        TEST_ASSERT_FALSE_MESSAGE(otaAssetUrlAllowed(url), url);
    }
    TEST_ASSERT_FALSE(otaAssetUrlAllowed(nullptr));
}

void test_an_asset_url_has_exactly_a_tag_and_a_file(void)
{
    const std::string base = "https://github.com/xbach/spojboard-firmware/releases/download/";
    const char* const bad[] = {
        "",           "r10",          "r10/",        "/a.bin",          "r/a.bin",       "v10/a.bin",
        "r1x/a.bin",  "r10/x/a.bin",  "r10/../a.bin", "../r10/a.bin",   "r10/a.bin?x=1", "r10/a.bin#x",
        "r10/%2e%2e", "r10/a b.bin",  "r10/a.bin\r\nX: y", "r10/a\\b.bin", "r10/a@b.bin", "r10/..",
    };
    for (const char* tail : bad)
    {
        TEST_ASSERT_FALSE_MESSAGE(otaAssetUrlAllowed((base + tail).c_str()), tail);
    }
}

// ------------------------------------------------------------ redirect target

void test_https_redirects_are_accepted_on_any_host(void)
{
    TEST_ASSERT_TRUE(otaRedirectUrlAllowed("https://release-assets.githubusercontent.com/x/1/a?sp=r&sig=a%2Bb"));
    // The host name GitHub used before it, and one it might use next.
    TEST_ASSERT_TRUE(otaRedirectUrlAllowed("https://objects.githubusercontent.com/x/1/a?sp=r"));
    TEST_ASSERT_TRUE(otaRedirectUrlAllowed("https://assets.example.net/a"));
}

void test_unusable_redirects_are_refused(void)
{
    const char* const bad[] = {
        "", "/relative", "http://release-assets.githubusercontent.com/a", "https://", "https:///a", "https://host",
        "https://user@host/a", "https://host:8443/a", "https://ho st/a", "https://host/a b", "https://host/a\r\nX: y",
        "https://[::1]/a", "ftp://host/a",
    };
    for (const char* url : bad)
    {
        TEST_ASSERT_FALSE_MESSAGE(otaRedirectUrlAllowed(url), url);
    }
    TEST_ASSERT_FALSE(otaRedirectUrlAllowed(nullptr));
}

// ------------------------------------------------------------------- digest

static const char* const R10_DIGEST = "sha256:6c3e56494c650c8175584ab89858751ee3b6017fdaaf7707a4f09df02d5ca81b";

void test_a_github_digest_parses(void)
{
    uint8_t out[OTA_SHA256_LEN];
    TEST_ASSERT_TRUE(otaParseSha256Digest(R10_DIGEST, out));
    TEST_ASSERT_EQUAL_HEX8(0x6c, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0x3e, out[1]);
    TEST_ASSERT_EQUAL_HEX8(0x1b, out[31]);
}

void test_a_missing_or_malformed_digest_is_refused(void)
{
    uint8_t out[OTA_SHA256_LEN];
    const std::string good = R10_DIGEST;
    TEST_ASSERT_FALSE(otaParseSha256Digest(nullptr, out));
    TEST_ASSERT_FALSE(otaParseSha256Digest("", out));
    TEST_ASSERT_FALSE(otaParseSha256Digest("sha256:", out));
    TEST_ASSERT_FALSE(otaParseSha256Digest(good.substr(7).c_str(), out));                  // no algorithm
    TEST_ASSERT_FALSE(otaParseSha256Digest(("md5:" + good.substr(7)).c_str(), out));       // another one
    TEST_ASSERT_FALSE(otaParseSha256Digest(good.substr(0, good.size() - 1).c_str(), out)); // short
    TEST_ASSERT_FALSE(otaParseSha256Digest((good + "0").c_str(), out));                    // long
    std::string notHex = good;
    notHex[20] = 'g';
    TEST_ASSERT_FALSE(otaParseSha256Digest(notHex.c_str(), out));
}

void test_only_an_identical_digest_matches(void)
{
    uint8_t a[OTA_SHA256_LEN], b[OTA_SHA256_LEN];
    TEST_ASSERT_TRUE(otaParseSha256Digest(R10_DIGEST, a));
    memcpy(b, a, sizeof(b));
    TEST_ASSERT_TRUE(otaDigestMatches(a, b));
    for (size_t i = 0; i < OTA_SHA256_LEN; i++)
    {
        memcpy(b, a, sizeof(b));
        b[i] ^= 0x01;
        TEST_ASSERT_FALSE(otaDigestMatches(a, b));
    }
}

// -------------------------------------------------------- certificate dates

static struct tm utc(int y, int mo, int d, int h, int mi, int s)
{
    struct tm t = {};
    t.tm_year = y - 1900;
    t.tm_mon = mo - 1;
    t.tm_mday = d;
    t.tm_hour = h;
    t.tm_min = mi;
    t.tm_sec = s;
    return t;
}

void test_certificate_dates(void)
{
    const OtaCertTime from = {2026, 10, 28, 0, 0, 0};
    const OtaCertTime to = {2027, 1, 25, 23, 59, 59};

    TEST_ASSERT_TRUE(otaCertDatesValid(from, to, utc(2026, 12, 23, 12, 0, 0)));
    TEST_ASSERT_TRUE(otaCertDatesValid(from, to, utc(2026, 10, 28, 0, 0, 0)));
    TEST_ASSERT_TRUE(otaCertDatesValid(from, to, utc(2027, 1, 25, 23, 59, 59)));

    TEST_ASSERT_FALSE(otaCertDatesValid(from, to, utc(2027, 1, 26, 0, 0, 0)));
    TEST_ASSERT_FALSE(otaCertDatesValid(from, to, utc(2026, 10, 27, 23, 59, 59)));
    TEST_ASSERT_FALSE(otaCertDatesValid(from, to, utc(1970, 1, 1, 0, 0, 0))); // clock never set
}

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_real_release_assets_are_accepted);
    RUN_TEST(test_other_sources_are_refused);
    RUN_TEST(test_an_asset_url_has_exactly_a_tag_and_a_file);
    RUN_TEST(test_https_redirects_are_accepted_on_any_host);
    RUN_TEST(test_unusable_redirects_are_refused);
    RUN_TEST(test_a_github_digest_parses);
    RUN_TEST(test_a_missing_or_malformed_digest_is_refused);
    RUN_TEST(test_only_an_identical_digest_matches);
    RUN_TEST(test_certificate_dates);
    return UNITY_END();
}
