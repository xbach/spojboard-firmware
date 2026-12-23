#include "WebAuth.h"

#include <string.h>
#include <strings.h>

namespace
{
// Compare two NUL-terminated strings in buffers of at least `size` bytes, in a
// time that does not depend on where they differ. Bytes after the NUL are ignored.
bool secretEquals(const char* a, const char* b, size_t size)
{
    volatile uint8_t diff = 0;
    uint8_t aLive = 0xFF;
    uint8_t bLive = 0xFF;
    for (size_t i = 0; i < size; i++)
    {
        const uint8_t ca = (uint8_t)a[i] & aLive;
        const uint8_t cb = (uint8_t)b[i] & bLive;
        aLive &= (uint8_t)(0 - (ca != 0));
        bLive &= (uint8_t)(0 - (cb != 0));
        diff = diff | (ca ^ cb);
    }
    return diff == 0;
}

bool hasSession(const char* token, const char* cookies)
{
    char sent[SESSION_TOKEN_LEN + 1] = {};
    return isSessionToken(token) && extractCookie(cookies, SESSION_COOKIE_NAME, sent, sizeof(sent)) &&
           secretEquals(sent, token, sizeof(sent));
}

// Browsers open a page with "Accept: text/html,...". fetch(), curl and Home
// Assistant do not.
bool opensPage(const char* accept)
{
    static const char HTML[] = "text/html";
    return accept && strncmp(accept, HTML, sizeof(HTML) - 1) == 0;
}

int base64Value(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    if (c == '+')
        return 62;
    return c == '/' ? 63 : -1;
}
} // namespace

AccessVerdict checkAccess(bool apMode, const char* password, const char* token, const char* path, const char* accept,
                          const char* cookies)
{
    if (apMode)
        return AccessVerdict::Allow;
    if (!password)
        return AccessVerdict::NotReady;
    if (!*password || hasSession(token, cookies))
        return AccessVerdict::Allow;
    if (path && strcmp(path, LOGIN_PATH) == 0)
        return AccessVerdict::Allow;
    return opensPage(accept) ? AccessVerdict::ShowLogin : AccessVerdict::Unauthorized;
}

bool passwordMatches(const char* attempt, const char* password)
{
    if (!attempt || !password || !*password)
        return false;

    char padded[WEB_PASSWORD_MAX + 1] = {};
    const size_t len = strlen(attempt);
    if (len == 0 || len > WEB_PASSWORD_MAX)
        return false;
    memcpy(padded, attempt, len);
    return secretEquals(padded, password, sizeof(padded));
}

void formatSessionToken(const uint8_t random[SESSION_TOKEN_BYTES], char out[SESSION_TOKEN_LEN + 1])
{
    static const char HEX_DIGITS[] = "0123456789abcdef";
    for (size_t i = 0; i < SESSION_TOKEN_BYTES; i++)
    {
        out[2 * i] = HEX_DIGITS[random[i] >> 4];
        out[2 * i + 1] = HEX_DIGITS[random[i] & 0x0F];
    }
    out[SESSION_TOKEN_LEN] = '\0';
}

bool isSessionToken(const char* token)
{
    return token && strlen(token) == SESSION_TOKEN_LEN && strspn(token, "0123456789abcdef") == SESSION_TOKEN_LEN;
}

bool extractCookie(const char* header, const char* name, char* out, size_t outSize)
{
    out[0] = '\0';
    if (!header || !name || !*name)
        return false;

    const size_t nameLen = strlen(name);
    for (const char* p = header; *p;)
    {
        p += strspn(p, " \t;");
        const size_t pairLen = strcspn(p, ";");
        // The whole name, so that "xspojboard=" does not match.
        if (pairLen > nameLen && strncmp(p, name, nameLen) == 0 && p[nameLen] == '=')
        {
            const size_t valueLen = pairLen - nameLen - 1;
            if (valueLen == 0 || valueLen >= outSize)
                return false;
            memcpy(out, p + nameLen + 1, valueLen);
            out[valueLen] = '\0';
            return true;
        }
        p += pairLen;
    }
    return false;
}

bool extractBasicPassword(const char* header, char* out, size_t outSize)
{
    static const char SCHEME[] = "Basic ";
    out[0] = '\0';
    if (!header || strncasecmp(header, SCHEME, sizeof(SCHEME) - 1) != 0)
        return false;

    const char* p = header + sizeof(SCHEME) - 1;
    p += strspn(p, " ");

    // "user:password" in base64. The password starts after the first colon.
    uint32_t bits = 0;
    int bitCount = 0;
    size_t len = 0;
    bool inPassword = false;
    bool valid = true;
    for (; *p && *p != '='; p++)
    {
        const int value = base64Value(*p);
        if (value < 0)
        {
            valid = false;
            break;
        }
        bits = (bits << 6) | (uint32_t)value;
        bitCount += 6;
        if (bitCount < 8)
            continue;
        bitCount -= 8;
        const char c = (char)((bits >> bitCount) & 0xFF);
        if (!inPassword)
        {
            inPassword = (c == ':');
            continue;
        }
        // A NUL would end the text early and hide what follows it.
        if (c == '\0' || len + 1 >= outSize)
        {
            valid = false;
            break;
        }
        out[len++] = c;
    }

    valid = valid && p[strspn(p, "= ")] == '\0' && len > 0;
    out[valid ? len : 0] = '\0';
    return valid;
}

PasswordChange passwordChange(bool remove, const char* typed, const char* confirm, const char** problem)
{
    const size_t len = typed ? strlen(typed) : 0;
    *problem = nullptr;

    if (remove && len > 0)
        *problem = "Either type a new device password or tick \"Remove password\", not both.";
    else if (confirm && strcmp(typed ? typed : "", confirm) != 0)
        *problem = "The two device passwords do not match.";
    else if (len > 0 && len < WEB_PASSWORD_MIN)
        *problem = "The device password needs at least 8 characters.";
    else if (len > WEB_PASSWORD_MAX)
        *problem = "The device password is too long. Use at most 32 characters, fewer with accents.";

    if (*problem)
        return PasswordChange::Invalid;
    if (remove)
        return PasswordChange::Remove;
    return len > 0 ? PasswordChange::Set : PasswordChange::Keep;
}

uint32_t LoginThrottle::waitSeconds(uint32_t nowMs) const
{
    const uint32_t elapsed = nowMs - lastFailureMs;
    if (failures < FREE_ATTEMPTS || elapsed >= WAIT_MS)
        return 0;
    return (WAIT_MS - elapsed + 999) / 1000;
}

void LoginThrottle::failed(uint32_t nowMs)
{
    if (failures < FREE_ATTEMPTS)
        failures++;
    lastFailureMs = nowMs;
}

void LoginThrottle::succeeded()
{
    failures = 0;
}
