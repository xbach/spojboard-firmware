// Which restarts count as a fault, and the text for each.
//
// The numbers here are the ones the ESP32 core uses. ResetReason.cpp compares
// the enum with the core in every firmware build.
#include <cstdint>
#include <string>
#include <unity.h>

#include "../../src/utils/ResetReason.h"
#include "../../src/utils/ResetReason.cpp"

// The two types the font file needs, with the fields in Adafruit_GFX order.
struct GFXglyph
{
    uint16_t bitmapOffset;
    uint8_t width, height, xAdvance;
    int8_t xOffset, yOffset;
};
struct GFXfont
{
    uint8_t* bitmap;
    GFXglyph* glyph;
    uint16_t first, last;
    uint8_t yAdvance;
};
#define PROGMEM
#include "../../src/fonts/DepartureMono4pt8b.h"

struct Expected
{
    int value;
    bool abnormal;
    const char* text;
};

static const Expected ALL[] = {
    {0, true, "unknown"},
    {1, false, "power on"},
    {2, false, "reset button"},
    {3, false, "software restart"},
    {4, true, "crash"},
    {5, true, "interrupt watchdog"},
    {6, true, "task watchdog"},
    {7, true, "watchdog"},
    {8, false, "deep sleep"},
    {9, true, "low voltage"},
    {10, false, "SDIO reset"},
    {11, false, "USB reset"},
    {12, false, "JTAG reset"},
    {13, true, "eFuse error"},
    {14, true, "power glitch"},
    {15, true, "CPU lockup"},
};

void setUp(void) {}
void tearDown(void) {}

void test_every_reason_has_its_class(void)
{
    for (const Expected& e : ALL)
    {
        TEST_ASSERT_EQUAL_MESSAGE(e.abnormal, isAbnormalReset(static_cast<ResetReason>(e.value)), e.text);
    }
}

void test_every_reason_has_its_text(void)
{
    for (const Expected& e : ALL)
    {
        TEST_ASSERT_EQUAL_STRING(e.text, resetReasonText(static_cast<ResetReason>(e.value)));
    }
}

void test_a_value_that_is_not_in_the_list_is_an_unknown_fault(void)
{
    const int others[] = {-1, 16, 99};
    for (int value : others)
    {
        TEST_ASSERT_TRUE(isAbnormalReset(static_cast<ResetReason>(value)));
        TEST_ASSERT_EQUAL_STRING("unknown", resetReasonText(static_cast<ResetReason>(value)));
    }
}

// Same values as the screen: drawDiagnostic() starts at x = 2 in the small font.
// The narrowest panel is 128x32.
static const int START_X = 2;
static const int PANEL_WIDTH_PX = 128;
static const char* const LINE_PREFIX = "";

// First column to the right of the last lit pixel.
static int rightEdge(const std::string& line)
{
    const GFXfont& font = DepartureMono_Regular4pt8b;
    int x = START_X;
    int edge = 0;
    for (const char c : line)
    {
        const GFXglyph& glyph = font.glyph[static_cast<uint8_t>(c) - font.first];
        const int glyphEdge = x + glyph.xOffset + glyph.width;
        edge = glyphEdge > edge ? glyphEdge : edge;
        x += glyph.xAdvance;
    }
    return edge;
}

void test_every_line_fits_the_narrowest_panel(void)
{
    for (const Expected& e : ALL)
    {
        const std::string line = std::string(LINE_PREFIX) + resetReasonText(static_cast<ResetReason>(e.value));
        TEST_ASSERT_LESS_OR_EQUAL_MESSAGE(PANEL_WIDTH_PX, rightEdge(line), line.c_str());
    }
}

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_reason_has_its_class);
    RUN_TEST(test_every_reason_has_its_text);
    RUN_TEST(test_a_value_that_is_not_in_the_list_is_an_unknown_fault);
    RUN_TEST(test_every_line_fits_the_narrowest_panel);
    return UNITY_END();
}
