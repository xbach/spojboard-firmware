#ifndef REQUEST_GUARD_H
#define REQUEST_GUARD_H

// Which HTTP requests the web server acts on. Pure: no Arduino, no server
// headers, tested in test/test_requestguard.
//
// Two rules:
//
//   Host    The request must be addressed to this device: its IP address, its
//           DHCP host name, or that name under a suffix home routers use
//           (.local, .lan, .home, .fritz.box, ...).
//   Origin  A request that can change something must come from the device's own
//           page. Browsers state the page's origin on every POST. curl and Home
//           Assistant send none, and stay allowed.
//
// A read under another host name is redirected to the device's address instead
// of refused. In setup mode that is what lands a phone on 192.168.4.1.

enum class GuardVerdict
{
    Allow,
    RedirectToDevice, // a read under a name that is not the device's
    Refuse,
};

/**
 * @param isRead     true for GET and HEAD, false for every other method
 * @param host       Host header, null or "" when absent
 * @param origin     Origin header, null or "" when absent
 * @param deviceIp   address the client connected to, e.g. "192.168.1.50"
 * @param deviceName DHCP host name, e.g. "spojboard-9B9D2C"
 */
GuardVerdict guardRequest(bool isRead, const char* host, const char* origin, const char* deviceIp,
                          const char* deviceName);

#endif // REQUEST_GUARD_H
