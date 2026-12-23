// Every route the firmware registers must ask for the device password.
//
// The web server itself does not build on the desktop, so this suite reads the
// source: it collects every route, asks checkAccess() about each one, and checks
// that the server really calls it. PlatformIO runs the tests from the project
// directory, which is where "src" is.
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <unity.h>
#include <vector>

#include "../../src/network/WebAuth.h"
#include "../../src/network/WebAuth.cpp"

struct Route
{
    std::string file, path, method, uploadHandler;
    int args;
};

static std::string allSource, webServer, captivePortal;
static std::vector<Route> routes;
static int registrations = 0;

// Without comments, so that a commented-out check does not count.
static std::string readSource(const std::filesystem::path& path)
{
    std::ifstream in(path);
    std::stringstream buffer;
    buffer << in.rdbuf();
    const std::string raw = buffer.str();

    std::string out;
    bool inString = false;
    for (size_t i = 0; i < raw.size(); i++)
    {
        if (!inString && raw.compare(i, 2, "//") == 0)
        {
            i = raw.find('\n', i);
            if (i == std::string::npos)
                break;
        }
        else if (!inString && raw.compare(i, 2, "/*") == 0)
        {
            i = raw.find("*/", i + 2);
            if (i == std::string::npos)
                break;
            i++;
            continue;
        }
        else if (raw[i] == '\\' && i + 1 < raw.size())
        {
            out += raw[i++];
        }
        else if (raw[i] == '"')
        {
            inString = !inString;
        }
        out += raw[i];
    }
    return out;
}

static int count(const std::string& text, const std::string& needle)
{
    int n = 0;
    for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
        n++;
    return n;
}

// The body of "ConfigWebServer::name(args) {...}".
static std::string body(const std::string& signature)
{
    size_t at = webServer.find(" ConfigWebServer::" + signature + "\n{");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, signature.c_str());
    return webServer.substr(at, webServer.find("\n}", at) - at);
}

static void collectRoutes(const std::string& file, const std::string& text)
{
    static const std::regex call("(->|\\.)on\\(");
    for (std::sregex_iterator it(text.begin(), text.end(), call), end; it != end; ++it)
    {
        registrations++;
        const std::string rest = text.substr(it->position() + it->length());
        std::smatch m;
        const std::string start = rest.substr(0, 200);
        static const std::regex head("^\\s*(\"([^\"]*)\"|LOGIN_PATH)\\s*,\\s*(HTTP_[A-Z]+)?");
        if (!std::regex_search(start, m, head))
            continue; // counted, not understood: the inventory test fails

        // Up to the end of this call. The fourth argument is the upload handler.
        int depth = 1, argCount = 1;
        size_t len = 0;
        bool quoted = false;
        while (len < rest.size() && depth > 0)
        {
            const char c = rest[len++];
            if (quoted && c == '\\')
                len++;
            else if (c == '"')
                quoted = !quoted;
            else if (!quoted && strchr("([{", c))
                depth++;
            else if (!quoted && strchr(")]}", c))
                depth--;
            else if (!quoted && c == ',' && depth == 1)
                argCount++;
        }
        const std::string args = rest.substr(0, len);
        std::string upload;
        static const std::regex lambda("\\[[^\\]]*\\]\\(\\)\\s*\\{\\s*(\\w+)");
        int n = 0;
        for (std::sregex_iterator l(args.begin(), args.end(), lambda), none; l != none; ++l)
        {
            if (++n == 2)
                upload = (*l)[1];
        }
        routes.push_back({file, m[2].matched ? m[2].str() : LOGIN_PATH, m[3].matched ? m[3].str() : "any", upload, argCount});
    }
}

static void loadSource()
{
    for (const auto& entry : std::filesystem::recursive_directory_iterator("src"))
    {
        const std::string ext = entry.path().extension().string();
        if (ext != ".cpp" && ext != ".h")
            continue;
        const std::string text = readSource(entry.path());
        const std::string name = entry.path().filename().string();
        allSource += text;
        if (name == "ConfigWebServer.cpp")
            webServer = text;
        if (name == "CaptivePortal.cpp")
            captivePortal = text;
        collectRoutes(name, text);
    }
}

void test_every_registration_is_listed(void)
{
    for (const Route& r : routes)
        TEST_MESSAGE((r.method + " " + r.path + " (" + r.file + ")").c_str());
    TEST_ASSERT_GREATER_THAN_INT(30, (int)routes.size());
    TEST_ASSERT_EQUAL_INT_MESSAGE(registrations, (int)routes.size(), "a route this suite cannot read");
    for (const Route& r : routes)
        TEST_ASSERT_TRUE_MESSAGE(r.file == "ConfigWebServer.cpp" || r.file == "CaptivePortal.cpp", r.path.c_str());
}

void test_every_route_but_the_login_page_asks_for_the_password(void)
{
    static const char password[WEB_PASSWORD_MAX + 1] = "tramvaj22";
    static const char token[SESSION_TOKEN_LEN + 1] = "00112233445566778899aabbccddeeff";
    int open = 0;
    for (const Route& r : routes)
    {
        const bool allowed =
            checkAccess(false, password, token, r.path.c_str(), "*/*", "") == AccessVerdict::Allow;
        if (allowed)
            open++;
        TEST_ASSERT_EQUAL_MESSAGE(r.path == "/login", allowed, r.path.c_str());
    }
    TEST_ASSERT_EQUAL_INT(2, open); // GET and POST
}

// The middleware runs before every route and before onNotFound.
void test_the_server_asks_before_every_route(void)
{
    const std::string begin = body("begin()");
    const size_t gate = begin.find("server->addMiddleware([this](WebServer&, Middleware::Callback next)");
    TEST_ASSERT_TRUE(gate != std::string::npos);
    TEST_ASSERT_TRUE(begin.find("return admitRequest() ? next() : true;", gate) != std::string::npos);
    TEST_ASSERT_TRUE(gate < begin.find("server->on("));
    TEST_ASSERT_TRUE(gate < begin.find("server->begin()"));
    TEST_ASSERT_TRUE(begin.find("\"Cookie\"") < begin.find("server->collectHeaders("));

    const std::string admit = body("admitRequest()");
    TEST_ASSERT_EQUAL_INT(1, count(admit, "switch (checkSession())"));
    TEST_ASSERT_EQUAL_INT(1, count(admit, "return true;"));
    TEST_ASSERT_TRUE(admit.find("case AccessVerdict::Allow:\n            return true;") != std::string::npos);
    TEST_ASSERT_TRUE(body("checkSession()").find("return checkSession(server->uri().c_str());") != std::string::npos);
    const std::string session = body("checkSession(const char* path)");
    TEST_ASSERT_TRUE(session.find("checkAccess(apModeActive,") != std::string::npos);
    TEST_ASSERT_EQUAL_INT(1, count(session, "return "));
    TEST_ASSERT_TRUE(session.find("return needsLogin && hasBasicLogin() ? AccessVerdict::Allow : verdict;") !=
                     std::string::npos);
}

// A password in the request itself: only the right one, limited like the sign-in
// page, and never carried over to the next request.
void test_basic_login_is_limited_and_belongs_to_one_request(void)
{
    const std::string basic = body("hasBasicLogin()");
    TEST_ASSERT_EQUAL_INT(1, count(basic, "basicLogin = BasicLogin::Accepted;"));
    const size_t refused = basic.find("basicLogin = BasicLogin::Refused;");
    const size_t limit = basic.find("loginThrottle.waitSeconds(millis()) == 0");
    const size_t match = basic.find("if (passwordMatches(attempt, currentConfig->webPassword))");
    const size_t accepted = basic.find("basicLogin = BasicLogin::Accepted;");
    const size_t failed = basic.find("loginThrottle.failed(millis());");
    TEST_ASSERT_TRUE(failed != std::string::npos);
    TEST_ASSERT_TRUE(refused < limit && limit < match && match < accepted && accepted < failed);

    const std::string client = body("handleClient()");
    TEST_ASSERT_TRUE(client.find("basicLogin = BasicLogin::Unchecked;") < client.find("server->handleClient()"));
}

// Nothing may answer requests without passing that middleware.
void test_there_is_no_way_around_it(void)
{
    TEST_ASSERT_EQUAL_INT(1, count(allSource, "new DeviceWebServer("));
    TEST_ASSERT_EQUAL_INT(0, count(allSource, "new WebServer("));
    const char* const others[] = {"addHandler(",  "serveStatic(", "removeMiddleware(", "onFileUpload(",
                                  "WiFiServer",   "NetworkServer", "ArduinoOTA",       "httpd_"};
    for (const char* other : others)
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, count(allSource, other), other);
}

// An upload handler runs before the middleware, while the file is arriving.
void test_an_upload_is_refused_before_its_first_byte(void)
{
    int uploads = 0;
    for (const Route& r : routes)
    {
        if (r.args < 4)
            continue;
        uploads++;
        TEST_ASSERT_FALSE_MESSAGE(r.uploadHandler.empty(), "an upload handler this suite cannot read");
        const std::string handler = body(r.uploadHandler + "()");
        const size_t check = handler.find("checkSession() == AccessVerdict::Allow");
        const size_t stop = handler.find("if (!uploadAdmitted)\n    {\n        return;");
        const size_t use = handler.find("->handleUpload(");
        TEST_ASSERT_TRUE_MESSAGE(check != std::string::npos, r.path.c_str());
        TEST_ASSERT_TRUE_MESSAGE(check < stop && stop < use, r.path.c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, count(handler, "send"), "an upload handler must not answer");
    }
    TEST_ASSERT_EQUAL_INT(1, uploads);
    TEST_ASSERT_EQUAL_INT(1, count(allSource, "->handleUpload("));
    const std::string client = body("handleClient()");
    TEST_ASSERT_TRUE(client.find("uploadAdmitted = false;") < client.find("server->handleClient()"));
    TEST_ASSERT_TRUE(client.find("->dropUnfinishedForm()") < client.find("server->handleClient()"));
}

int main(int, char**)
{
    loadSource();
    UNITY_BEGIN();
    RUN_TEST(test_every_registration_is_listed);
    RUN_TEST(test_every_route_but_the_login_page_asks_for_the_password);
    RUN_TEST(test_the_server_asks_before_every_route);
    RUN_TEST(test_basic_login_is_limited_and_belongs_to_one_request);
    RUN_TEST(test_there_is_no_way_around_it);
    RUN_TEST(test_an_upload_is_refused_before_its_first_byte);
    return UNITY_END();
}
