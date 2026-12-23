#ifndef WEB_AUTH_H
#define WEB_AUTH_H

#include <stddef.h>
#include <stdint.h>

// The optional device password: who may use the web page. Pure: no Arduino, no
// server headers, tested in test/test_webauth.
//
// No password set, the default, means no check at all. Setup (AP) mode never
// asks: joining it needs the network password shown on the panel, and it is the
// way back after a forgotten password.
//
// Signing in sets a cookie that holds a random session token. The token is made
// when a password is set and stored next to it, so a sign-in survives a restart
// and a new password ends every session. It is not derived from the password, so
// it says nothing about it.
//
// The page is plain http. Someone who records the network traffic can read the
// password and the token; this check does not protect against that.

// Sizes exclude the terminating NUL. The password counts bytes, not characters.
static constexpr size_t WEB_PASSWORD_MIN = 8;
static constexpr size_t WEB_PASSWORD_MAX = 32;
static constexpr size_t SESSION_TOKEN_BYTES = 16;
static constexpr size_t SESSION_TOKEN_LEN = 2 * SESSION_TOKEN_BYTES;

#define SESSION_COOKIE_NAME "spojboard"
#define LOGIN_PATH "/login"

enum class AccessVerdict
{
    Allow,
    ShowLogin,    // a browser opening a page: send it to the sign-in page
    Unauthorized, // a script or a fetch() call: answer 401
    NotReady,     // the settings are not loaded yet
};

/**
 * Whether a request may reach its handler.
 * @param apMode   setup mode is active
 * @param password configured password, "" for none, null when not loaded yet
 * @param token    stored session token
 * @param path     requested path, without the query
 * @param accept   Accept header, null or "" when absent
 * @param cookies  Cookie header, null or "" when absent
 */
AccessVerdict checkAccess(bool apMode, const char* password, const char* token, const char* path, const char* accept,
                          const char* cookies);

/**
 * Whether a sign-in attempt matches. False when no password is configured.
 * @param password the configured password, in a buffer of WEB_PASSWORD_MAX + 1 bytes
 */
bool passwordMatches(const char* attempt, const char* password);

/** Write random bytes as the lower-case hex token. */
void formatSessionToken(const uint8_t random[SESSION_TOKEN_BYTES], char out[SESSION_TOKEN_LEN + 1]);

/** True for a string formatSessionToken() can have written. */
bool isSessionToken(const char* token);

/**
 * Read one cookie from a Cookie header.
 * @return false, with out set to "", when it is absent, empty or does not fit
 */
bool extractCookie(const char* header, const char* name, char* out, size_t outSize);

/**
 * Read the password from an "Authorization: Basic ..." header. The user name is
 * ignored: the device has one password and no users.
 * @return false, with out set to "", when it is absent, malformed, empty or does not fit
 */
bool extractBasicPassword(const char* header, char* out, size_t outSize);

enum class PasswordChange
{
    Keep,
    Set,
    Remove,
    Invalid,
};

/**
 * What a submitted settings form does to the password. An empty field keeps it:
 * every save of the tab posts the field.
 * @param remove  the "remove password" box is ticked
 * @param typed   new password, null or "" when none was typed
 * @param confirm repeated password, null when the form has no such field
 * @param problem set to the message for the user when Invalid
 */
PasswordChange passwordChange(bool remove, const char* typed, const char* confirm, const char** problem);

/**
 * Limits password guessing without blocking the caller. After FREE_ATTEMPTS wrong
 * passwords without a succeeded() between them, each further attempt has to wait. Counts for the whole
 * device; browsers that are signed in are not affected.
 */
class LoginThrottle
{
  public:
    static constexpr int FREE_ATTEMPTS = 5;
    static constexpr uint32_t WAIT_MS = 30UL * 1000UL;

    /** Seconds until the next attempt is accepted, 0 for now. */
    uint32_t waitSeconds(uint32_t nowMs) const;
    void failed(uint32_t nowMs);
    void succeeded();

  private:
    int failures = 0;
    uint32_t lastFailureMs = 0;
};

#endif // WEB_AUTH_H
