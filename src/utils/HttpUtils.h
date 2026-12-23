#pragma once

#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WString.h>

// The HTTPS client for every outgoing request. It accepts a server only when its
// certificate matches the host name and chains to a root in the Mozilla CA bundle
// that ships inside the framework. Otherwise the connection fails.
//
// Pass it to http.begin(client, url); it must outlive the request/retry cycle.
//
// Why a subclass and not a setup call at each use: no request can be made
// without the bundle, and requireValidDates() needs a check after the handshake.
// The bundle is attached on each connect, so it does not depend on what
// WiFiClientSecure::stop() keeps. Since Arduino core 3.3.9 it keeps the bundle;
// earlier cores cleared it.
//
// The clock is not needed for this check. The framework's mbedTLS is built
// without MBEDTLS_HAVE_TIME_DATE, so it does not look at validity dates, and a
// board without NTP still loads departures. requireValidDates() adds that check
// for the firmware update path.
//
// Note: arduino-esp32 3.x (NetworkClientSecure) has no setBufferSizes() - the
// mbedTLS record buffer (~16KB) is fixed in the precompiled framework. Internal-RAM
// relief for multi-panel + HTTPS therefore comes from the display side (reduced
// HUB75 color depth), not from shrinking TLS buffers here.
class SecureApiClient : public WiFiClientSecure
{
  public:
    using WiFiClientSecure::connect;

    // Also refuse a server certificate that is outside its validity dates. The
    // clock must be set, see waitForClock().
    void requireValidDates()
    {
        checkDates = true;
    }

    // The overload HTTPClient calls.
    int connect(const char* host, uint16_t port, int32_t timeout) override;

  private:
    bool checkDates = false;
};

// Read HTTP response using chunked reading (faster than getString's character-by-character)
// Set debugMode=true to enable detailed chunk reading logs
String readHttpResponse(HTTPClient& http, size_t maxSize, bool debugMode = false);
