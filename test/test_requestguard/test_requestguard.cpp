// Which HTTP requests the device's web server acts on. A state-changing request
// must be addressed to the device itself and, when a browser sent it, must come
// from the device's own page. Every rule has an accepted and a refused case.
#include <unity.h>

#include "../../src/network/RequestGuard.h"
#include "../../src/network/RequestGuard.cpp"

static const char* const IP = "192.168.1.50";
static const char* const AP_IP = "192.168.4.1";
static const char* const NAME = "spojboard-9B9D2C";

static GuardVerdict post(const char* host, const char* origin, const char* ip = IP)
{
    return guardRequest(false, host, origin, ip, NAME);
}

static GuardVerdict get(const char* host, const char* origin = "", const char* ip = IP)
{
    return guardRequest(true, host, origin, ip, NAME);
}

#define ALLOWED(v) TEST_ASSERT_EQUAL_INT((int)GuardVerdict::Allow, (int)(v))
#define REFUSED(v) TEST_ASSERT_EQUAL_INT((int)GuardVerdict::Refuse, (int)(v))
#define REDIRECTED(v) TEST_ASSERT_EQUAL_INT((int)GuardVerdict::RedirectToDevice, (int)(v))

void test_the_devices_own_page_can_post(void)
{
    ALLOWED(post("192.168.1.50", "http://192.168.1.50"));
    ALLOWED(post("192.168.1.50:80", "http://192.168.1.50"));
    ALLOWED(post("spojboard-9B9D2C", "http://spojboard-9b9d2c"));
    ALLOWED(post("spojboard-9b9d2c.local", "http://spojboard-9b9d2c.local"));
    ALLOWED(post("spojboard-9b9d2c.fritz.box", "http://spojboard-9b9d2c.fritz.box"));
}

// curl and Home Assistant send no Origin.
void test_a_client_without_an_origin_can_post(void)
{
    ALLOWED(post("192.168.1.50", ""));
    ALLOWED(post("192.168.1.50", nullptr));
    ALLOWED(post("spojboard-9B9D2C.lan", ""));
}

void test_setup_mode_can_post(void)
{
    ALLOWED(post("192.168.4.1", "http://192.168.4.1", AP_IP));
    ALLOWED(post("192.168.4.1", "", AP_IP));
}

void test_another_origin_cannot_post(void)
{
    const char* const bad[] = {
        "http://example.com",       "https://192.168.1.50",        "http://192.168.1.51",
        "http://192.168.1.50:8080", "http://192.168.1.50.example.com", "http://example.com/192.168.1.50",
        "http://192.168.1.50/",     "http://192.168.1.50@example.com", "null",
        "file://",                  "192.168.1.50",                "http://",
        "http://spojboard-9b9d2c",  "chrome-extension://abc",      "http://192.168.1.50 http://192.168.1.50",
    };
    for (const char* origin : bad)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)GuardVerdict::Refuse, (int)post("192.168.1.50", origin), origin);
    }
    REFUSED(post("192.168.4.1", "http://example.com", AP_IP));
}

void test_a_post_to_another_host_is_refused(void)
{
    const char* const bad[] = {
        "example.com", "192.168.1.51",  "192.168.1.50:8080", "192.168.1.50.example.com", "192.168.1.50@example.com",
        "",            "localhost",     "spojboard",         "spojboard-000000",         "spojboard-9b9d2c.example.com",
        "[::1]",       "192.168.1.500", "192.168.1.50:",     "192.168.1.50:80x",         "xspojboard-9b9d2c.local",
        "spojboard-9b9d2c.local.example.com", "192.168.1.50..", "192.168.1.50:99999999999",
    };
    for (const char* host : bad)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)GuardVerdict::Refuse, (int)post(host, ""), host);
    }
    REFUSED(post(nullptr, ""));
    // Both headers must name the device.
    REFUSED(post("example.com", "http://example.com"));
    REFUSED(post("example.com", "http://example.com", AP_IP));
    // One trailing dot is the same name.
    ALLOWED(post("spojboard-9b9d2c.", ""));
}

// Before the device has an address, no Host may match the placeholder.
void test_an_unset_address_matches_nothing(void)
{
    REFUSED(post("0.0.0.0", "", "0.0.0.0"));
    REFUSED(post("", "", ""));
}

// A read under another name is sent to the device's address.
void test_reads_are_answered_only_under_the_devices_name(void)
{
    ALLOWED(get("192.168.1.50"));
    ALLOWED(get("spojboard-9b9d2c.lan"));
    ALLOWED(get("192.168.4.1", "", AP_IP));
    ALLOWED(get("192.168.1.50", "http://example.com"));

    REDIRECTED(get("example.com"));
    REDIRECTED(get("tabule.lan"));
    REDIRECTED(get(""));
    REDIRECTED(get("captive.apple.com", "", AP_IP));
}

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_devices_own_page_can_post);
    RUN_TEST(test_a_client_without_an_origin_can_post);
    RUN_TEST(test_setup_mode_can_post);
    RUN_TEST(test_another_origin_cannot_post);
    RUN_TEST(test_a_post_to_another_host_is_refused);
    RUN_TEST(test_an_unset_address_matches_nothing);
    RUN_TEST(test_reads_are_answered_only_under_the_devices_name);
    return UNITY_END();
}
