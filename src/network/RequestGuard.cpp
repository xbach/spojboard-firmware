#include "RequestGuard.h"

#include <string.h>

namespace
{
// Name suffixes a home network gives its devices. All are either reserved for
// private use or owned by the router vendor.
const char* const LOCAL_SUFFIXES[] = {"local",       "lan",       "home",         "home.arpa", "internal",
                                      "localdomain", "fritz.box", "speedport.ip"};

struct Authority
{
    char host[64]; // lower case, without a trailing dot
    int port;
};

// Parse "host" or "host:port". Letters, digits, dots, dashes and underscores
// only, so a user name, a path, a list or an IPv6 literal does not parse.
bool parseAuthority(const char* s, Authority& out)
{
    if (!s)
        return false;

    size_t n = 0;
    for (; *s && *s != ':'; s++)
    {
        char c = *s;
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
        if (!ok || n >= sizeof(out.host) - 1)
            return false;
        out.host[n++] = c;
    }
    if (n > 0 && out.host[n - 1] == '.')
        n--;
    out.host[n] = '\0';
    if (n == 0)
        return false;

    out.port = 80;
    if (*s == ':')
    {
        s++;
        if (!*s)
            return false;
        out.port = 0;
        for (; *s; s++)
        {
            if (*s < '0' || *s > '9')
                return false;
            out.port = out.port * 10 + (*s - '0');
            if (out.port > 65535)
                return false;
        }
    }
    return true;
}

bool isDevice(const Authority& a, const char* deviceIp, const char* deviceName)
{
    if (a.port != 80)
        return false;

    Authority self;
    if (parseAuthority(deviceIp, self) && strcmp(self.host, "0.0.0.0") != 0 && strcmp(a.host, self.host) == 0)
        return true;

    if (!parseAuthority(deviceName, self))
        return false;
    const size_t len = strlen(self.host);
    if (strncmp(a.host, self.host, len) != 0)
        return false;
    if (a.host[len] == '\0')
        return true;
    if (a.host[len] != '.')
        return false;
    for (const char* suffix : LOCAL_SUFFIXES)
    {
        if (strcmp(a.host + len + 1, suffix) == 0)
            return true;
    }
    return false;
}

bool isSameOrigin(const char* origin, const Authority& host)
{
    static const char SCHEME[] = "http://";
    const size_t len = sizeof(SCHEME) - 1;
    Authority a;
    return strncmp(origin, SCHEME, len) == 0 && parseAuthority(origin + len, a) && a.port == host.port &&
           strcmp(a.host, host.host) == 0;
}
} // namespace

GuardVerdict guardRequest(bool isRead, const char* host, const char* origin, const char* deviceIp,
                          const char* deviceName)
{
    Authority target;
    if (!parseAuthority(host, target) || !isDevice(target, deviceIp, deviceName))
        return isRead ? GuardVerdict::RedirectToDevice : GuardVerdict::Refuse;

    if (!isRead && origin && *origin && !isSameOrigin(origin, target))
        return GuardVerdict::Refuse;

    return GuardVerdict::Allow;
}
