// The optional device password: who gets in, what a session cookie must look
// like, what the settings form does, and how guessing is slowed down.
#include <string.h>
#include <unity.h>

#include "../../src/network/WebAuth.h"
#include "../../src/network/WebAuth.cpp"

static const char PASSWORD[WEB_PASSWORD_MAX + 1] = "tramvaj22";
static const char TOKEN[SESSION_TOKEN_LEN + 1] = "00112233445566778899aabbccddeeff";
static const char* const COOKIE = "spojboard=00112233445566778899aabbccddeeff";
static const char* const BROWSER = "text/html,application/xhtml+xml,*/*;q=0.8";

#define VERDICT(expected, actual) TEST_ASSERT_EQUAL_INT((int)AccessVerdict::expected, (int)(actual))
#define CHANGE(expected, actual) TEST_ASSERT_EQUAL_INT((int)PasswordChange::expected, (int)(actual))

// ---------------------------------------------------------------- access

void test_without_a_password_everything_is_open(void)
{
    VERDICT(Allow, checkAccess(false, "", "", "/", BROWSER, ""));
    VERDICT(Allow, checkAccess(false, "", "", "/config-export", "*/*", nullptr));
    VERDICT(Allow, checkAccess(false, "", TOKEN, "/update", "", "spojboard=wrong"));
}

void test_setup_mode_never_asks(void)
{
    VERDICT(Allow, checkAccess(true, PASSWORD, TOKEN, "/", BROWSER, ""));
    VERDICT(Allow, checkAccess(true, PASSWORD, TOKEN, "/save", "*/*", nullptr));
    VERDICT(Allow, checkAccess(true, nullptr, nullptr, "/", BROWSER, ""));
}

void test_a_request_before_the_settings_are_loaded_is_refused(void)
{
    VERDICT(NotReady, checkAccess(false, nullptr, nullptr, "/", BROWSER, ""));
    VERDICT(NotReady, checkAccess(false, nullptr, nullptr, "/update", "*/*", COOKIE));
}

void test_a_browser_is_sent_to_the_login_page_and_a_script_gets_401(void)
{
    VERDICT(ShowLogin, checkAccess(false, PASSWORD, TOKEN, "/", BROWSER, ""));
    VERDICT(Unauthorized, checkAccess(false, PASSWORD, TOKEN, "/departures-data", "*/*", ""));
    VERDICT(Unauthorized, checkAccess(false, PASSWORD, TOKEN, "/rest-mode", nullptr, nullptr));
    VERDICT(Unauthorized, checkAccess(false, PASSWORD, TOKEN, "/rest-mode", "application/json, text/html", nullptr));
}

void test_only_the_exact_login_path_is_open(void)
{
    VERDICT(Allow, checkAccess(false, PASSWORD, TOKEN, "/login", BROWSER, ""));
    const char* const others[] = {"/login/", "/login/..", "/LOGIN", "//login", "/loginx", "login", "", "/%6cogin"};
    for (const char* path : others)
        VERDICT(ShowLogin, checkAccess(false, PASSWORD, TOKEN, path, BROWSER, ""));
    VERDICT(ShowLogin, checkAccess(false, PASSWORD, TOKEN, nullptr, BROWSER, ""));
}

void test_the_session_cookie_opens_every_path(void)
{
    VERDICT(Allow, checkAccess(false, PASSWORD, TOKEN, "/config-export", BROWSER, COOKIE));
    VERDICT(Allow, checkAccess(false, PASSWORD, TOKEN, "/update", "*/*",
                               "a=1; spojboard=00112233445566778899aabbccddeeff; b=2"));
}

void test_a_wrong_cookie_does_not(void)
{
    const char* const wrong[] = {
        "spojboard=",
        "spojboard=00112233445566778899aabbccddeefe",
        "spojboard=10112233445566778899aabbccddeeff",
        "spojboard=00112233445566778899aabbccddeef",
        "spojboard=00112233445566778899aabbccddeeff0",
        "xspojboard=00112233445566778899aabbccddeeff",
        "spojboard=tramvaj22",
        "00112233445566778899aabbccddeeff",
    };
    for (const char* cookie : wrong)
        VERDICT(Unauthorized, checkAccess(false, PASSWORD, TOKEN, "/save", "*/*", cookie));
}

// A password whose token never reached flash must not accept an empty cookie.
void test_a_missing_token_matches_nothing(void)
{
    VERDICT(Unauthorized, checkAccess(false, PASSWORD, "", "/save", "*/*", "spojboard="));
    VERDICT(Unauthorized, checkAccess(false, PASSWORD, "", "/save", "*/*", ""));
    VERDICT(Unauthorized, checkAccess(false, PASSWORD, "abc", "/save", "*/*", "spojboard=abc"));
    VERDICT(Unauthorized, checkAccess(false, PASSWORD, nullptr, "/save", "*/*", COOKIE));
}

// ---------------------------------------------------------------- password, token, cookie

void test_the_password_matches_only_itself(void)
{
    TEST_ASSERT_TRUE(passwordMatches("tramvaj22", PASSWORD));
    const char* const wrong[] = {"", "tramvaj2", "tramvaj222", "Tramvaj22", "xramvaj22", " tramvaj22"};
    for (const char* attempt : wrong)
        TEST_ASSERT_FALSE(passwordMatches(attempt, PASSWORD));
    TEST_ASSERT_FALSE(passwordMatches(nullptr, PASSWORD));
}

void test_an_empty_password_is_not_a_password(void)
{
    static const char NONE[WEB_PASSWORD_MAX + 1] = "";
    TEST_ASSERT_FALSE(passwordMatches("", NONE));
    TEST_ASSERT_FALSE(passwordMatches("anything", NONE));
}

void test_the_longest_password_is_compared_to_its_last_byte(void)
{
    static const char LONGEST[WEB_PASSWORD_MAX + 1] = "abcdefghijklmnopqrstuvwxyz012345";
    TEST_ASSERT_TRUE(passwordMatches("abcdefghijklmnopqrstuvwxyz012345", LONGEST));
    TEST_ASSERT_FALSE(passwordMatches("abcdefghijklmnopqrstuvwxyz012346", LONGEST));
    TEST_ASSERT_FALSE(passwordMatches("abcdefghijklmnopqrstuvwxyz0123456", LONGEST));
}

// A shorter password stored over a longer one leaves old bytes in the buffer.
void test_bytes_after_the_end_do_not_count(void)
{
    char stored[WEB_PASSWORD_MAX + 1] = "tramvaj22-older-text";
    stored[9] = '\0';
    TEST_ASSERT_TRUE(passwordMatches("tramvaj22", stored));
    TEST_ASSERT_FALSE(passwordMatches("tramvaj22-older-text", stored));
}

void test_the_token_is_the_random_bytes_as_hex(void)
{
    const uint8_t random[SESSION_TOKEN_BYTES] = {0x00, 0x0f, 0xf0, 0xff, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0xab};
    char token[SESSION_TOKEN_LEN + 1];
    formatSessionToken(random, token);
    TEST_ASSERT_EQUAL_STRING("000ff0ff0102030405060708090a0bab", token);
    TEST_ASSERT_TRUE(isSessionToken(token));
}

void test_a_cookie_is_found_by_its_whole_name(void)
{
    char out[8];
    TEST_ASSERT_TRUE(extractCookie("a=1;sb=two;  c=3", "sb", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("two", out);
    TEST_ASSERT_TRUE(extractCookie("xsb=1; sb=2", "sb", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("2", out);
    TEST_ASSERT_FALSE(extractCookie("sb", "sb", out, sizeof(out)));
    TEST_ASSERT_FALSE(extractCookie("sb=12345678", "sb", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(extractCookie(" ;; ", "sb", out, sizeof(out)));
    TEST_ASSERT_FALSE(extractCookie(nullptr, "sb", out, sizeof(out)));
}

// ---------------------------------------------------------------- settings form

static const char* problem;

void test_an_empty_field_keeps_the_password(void)
{
    CHANGE(Keep, passwordChange(false, "", "", &problem));
    CHANGE(Keep, passwordChange(false, nullptr, nullptr, &problem));
    TEST_ASSERT_NULL(problem);
}

void test_a_new_password_is_set(void)
{
    CHANGE(Set, passwordChange(false, "12345678", "12345678", &problem));
    CHANGE(Set, passwordChange(false, "abcdefghijklmnopqrstuvwxyz012345", nullptr, &problem));
    TEST_ASSERT_NULL(problem);
}

void test_removing_needs_the_box(void)
{
    CHANGE(Remove, passwordChange(true, "", "", &problem));
    TEST_ASSERT_NULL(problem);
}

// Anything stored other than what was typed would lock the owner out.
void test_a_password_that_cannot_be_kept_as_typed_is_refused(void)
{
    CHANGE(Invalid, passwordChange(false, "1234567", "1234567", &problem));
    TEST_ASSERT_NOT_NULL(problem);
    CHANGE(Invalid, passwordChange(false, "abcdefghijklmnopqrstuvwxyz0123456", nullptr, &problem));
    CHANGE(Invalid, passwordChange(false, "12345678", "12345679", &problem));
    CHANGE(Invalid, passwordChange(false, "12345678", "", &problem));
    CHANGE(Invalid, passwordChange(false, "", "12345678", &problem));
    CHANGE(Invalid, passwordChange(true, "12345678", "12345678", &problem));
    TEST_ASSERT_NOT_NULL(problem);
}

// ---------------------------------------------------------------- guessing

void test_five_wrong_passwords_then_one_try_per_half_minute(void)
{
    LoginThrottle throttle;
    for (int i = 0; i < LoginThrottle::FREE_ATTEMPTS; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(0, throttle.waitSeconds(1000));
        throttle.failed(1000);
    }
    TEST_ASSERT_EQUAL_UINT32(30, throttle.waitSeconds(1000));
    TEST_ASSERT_EQUAL_UINT32(1, throttle.waitSeconds(1000 + LoginThrottle::WAIT_MS - 1));
    TEST_ASSERT_EQUAL_UINT32(0, throttle.waitSeconds(1000 + LoginThrottle::WAIT_MS));

    throttle.failed(40000);
    TEST_ASSERT_EQUAL_UINT32(30, throttle.waitSeconds(40000));
}

void test_signing_in_clears_the_wait(void)
{
    LoginThrottle throttle;
    for (int i = 0; i < 9; i++)
        throttle.failed(1000);
    throttle.succeeded();
    TEST_ASSERT_EQUAL_UINT32(0, throttle.waitSeconds(1000));
}

void test_the_wait_survives_the_clock_wrapping(void)
{
    LoginThrottle throttle;
    for (int i = 0; i < LoginThrottle::FREE_ATTEMPTS; i++)
        throttle.failed(0xFFFFFFFFu - 999);
    TEST_ASSERT_EQUAL_UINT32(28, throttle.waitSeconds(1000));
    TEST_ASSERT_EQUAL_UINT32(0, throttle.waitSeconds(LoginThrottle::WAIT_MS));
}

// ---------------------------------------------------------------- Basic login

static void basic(const char* expected, const char* header)
{
    char out[WEB_PASSWORD_MAX + 1] = "old";
    TEST_ASSERT_EQUAL_MESSAGE(expected != nullptr, extractBasicPassword(header, out, sizeof(out)),
                              header ? header : "(null)");
    TEST_ASSERT_EQUAL_STRING(expected ? expected : "", out);
}

void test_a_script_can_send_the_password_itself(void)
{
    basic("tramvaj22", "Basic c3BvamJvYXJkOnRyYW12YWoyMg==");
    basic("tramvaj22", "basic   c3BvamJvYXJkOnRyYW12YWoyMg==");
    basic("tramvaj22", "Basic OnRyYW12YWoyMg=="); // no user name
    basic("a:b:c", "Basic dXNlcjphOmI6Yw==");     // colons belong to the password
    basic("tramvaj2", "Basic eDp0cmFtdmFqMg"); // no padding
    basic("abcdefghijklmnopqrstuvwxyz012345", "Basic YS1sb25nLXVzZXItbmFtZS10aGF0LWlzLW5vdC1rZXB0LWFueXdoZXJlOmFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3eHl6MDEyMzQ1");
}

void test_a_broken_basic_header_is_no_password(void)
{
    basic(nullptr, nullptr);
    const char* const headers[] = {
        "", "Basic", "Basic ", "Bearer c3BvamJvYXJkOnRyYW12YWoyMg==", "c3BvamJvYXJkOnRyYW12YWoyMg==", "Basicc3BvamJvYXJkOnRyYW12YWoyMg==",
        "Basic dHJhbXZhajIy",      // no colon
        "Basic c3BvamJvYXJkOg==",     // empty
        "Basic c3BvamJvYXJkOnRyYW12YWoyMg==!",
        "Basic c3BvamJv*YXJkOnRyYW12YWoyMg==", // one character too many
        "Basic c3BvamJv*XJkOnRyYW12YWoyMg==",
        "Basic c3BvamJvYXJkOnRyYW12YWoyMg===c3BvamJvYXJkOnRyYW12YWoyMg==",
        "Basic eDp0cmFtdmFqMjIAeg==", // a NUL hides the rest
        "Basic eDphYmNkZWZnaGlqa2xtbm9wcXJzdHV2d3h5ejAxMjM0NTY=", // 33 bytes
    };
    for (const char* header : headers)
        basic(nullptr, header);
}

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_without_a_password_everything_is_open);
    RUN_TEST(test_setup_mode_never_asks);
    RUN_TEST(test_a_request_before_the_settings_are_loaded_is_refused);
    RUN_TEST(test_a_browser_is_sent_to_the_login_page_and_a_script_gets_401);
    RUN_TEST(test_only_the_exact_login_path_is_open);
    RUN_TEST(test_the_session_cookie_opens_every_path);
    RUN_TEST(test_a_wrong_cookie_does_not);
    RUN_TEST(test_a_missing_token_matches_nothing);
    RUN_TEST(test_the_password_matches_only_itself);
    RUN_TEST(test_an_empty_password_is_not_a_password);
    RUN_TEST(test_the_longest_password_is_compared_to_its_last_byte);
    RUN_TEST(test_bytes_after_the_end_do_not_count);
    RUN_TEST(test_the_token_is_the_random_bytes_as_hex);
    RUN_TEST(test_a_cookie_is_found_by_its_whole_name);
    RUN_TEST(test_a_script_can_send_the_password_itself);
    RUN_TEST(test_a_broken_basic_header_is_no_password);
    RUN_TEST(test_an_empty_field_keeps_the_password);
    RUN_TEST(test_a_new_password_is_set);
    RUN_TEST(test_removing_needs_the_box);
    RUN_TEST(test_a_password_that_cannot_be_kept_as_typed_is_refused);
    RUN_TEST(test_five_wrong_passwords_then_one_try_per_half_minute);
    RUN_TEST(test_signing_in_clears_the_wait);
    RUN_TEST(test_the_wait_survives_the_clock_wrapping);
    return UNITY_END();
}
