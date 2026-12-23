#include "LoginPage.h"
#include "WebTemplates.h"
#include "../WebAuth.h"

String buildLoginPage(const String& message)
{
    String html = FPSTR(HTML_HEADER);

    html += "<div class='header'><div class='header-top'>";
    html += "<div class='header-title'><h1>SpojBoard</h1>";
    html += "<div class='header-subtitle'>Sign in</div></div></div></div>";

    html += "<div class='content'>";

    if (message.length() > 0)
    {
        html += "<div class='banner banner-error' style='margin-bottom:24px;'>";
        html += "<span class='status-dot'></span>";
        html += "<div><strong>" + message + "</strong></div>";
        html += "</div>";
    }

    html += "<div class='form-group'>";
    html += "<form method='POST' action='" LOGIN_PATH "'>";
    html += "<label for='pw'>DEVICE PASSWORD</label>";
    html += "<input type='password' id='pw' name='pw' autocomplete='current-password' autofocus required>";
    html += "<button type='submit' class='btn-primary' style='margin-top:16px;'>Sign in</button>";
    html += "</form>";
    html += "<div class='help-text'>You stay signed in on this browser.</div>";
    html += "<div class='help-text'>Forgot the password? Turn off your WiFi router, restart the device and wait for "
            "the setup network on the display. The page opens there without a password.</div>";
    html += "</div>";

    html += "</div>"; // End content
    html += FPSTR(HTML_FOOTER);
    return html;
}
