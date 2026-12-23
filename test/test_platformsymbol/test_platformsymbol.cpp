// Platform symbol matching (TA-0958). Each entry of platformSymbolMap maps a
// platform value or a stop ID to an arrow, with an optional color:
// "B=3:RED,ID:U693Z2P=7". This suite pins two things: an entry without a color
// still matches exactly as it did before colors existed, and the ':' of the
// color is never confused with the ':' of the "ID:" key prefix.
#include <unity.h>

#include <cstring>

#include "../../src/display/PlatformSymbol.h"
#include "../../src/display/PlatformSymbol.cpp"

static void expectSymbol(const char* platform, const char* stopId, const char* map, char glyph, const char* color)
{
    const PlatformSymbol symbol = findPlatformSymbol(platform, stopId, map);
    TEST_ASSERT_EQUAL_CHAR(glyph, symbol.glyph);
    TEST_ASSERT_EQUAL_STRING(color, symbol.color);
}

void test_an_entry_without_a_color_reports_none(void)
{
    expectSymbol("B", "", "B=3", '3', "");
}

void test_an_entry_with_a_color_reports_it(void)
{
    expectSymbol("B", "", "B=3:RED", '3', "RED");
}

// The key has a colon too, so the color must be looked for after the '='.
void test_a_stop_id_entry_keeps_its_own_colon(void)
{
    expectSymbol("", "U693Z2P", "ID:U693Z2P=7:GREEN", '7', "GREEN");
    expectSymbol("", "U693Z2P", "ID:U693Z2P=7", '7', "");
}

void test_matching_ignores_case(void)
{
    expectSymbol("b", "", "B=3:RED", '3', "RED");
    expectSymbol("", "u693z2p", "ID:U693Z2P=7:GREEN", '7', "GREEN");
}

void test_a_platform_entry_wins_over_an_earlier_stop_id_entry(void)
{
    expectSymbol("B", "U693Z2P", "ID:U693Z2P=7:GREEN,B=3:RED", '3', "RED");
}

// The skipped entry must not leave its color behind.
void test_an_entry_with_an_invalid_arrow_is_skipped(void)
{
    expectSymbol("B", "", "B=9:RED,B=2:BLUE", '2', "BLUE");
    expectSymbol("B", "", "B=9:RED,B=2", '2', "");
    expectSymbol("B", "", "B=9:RED", '\0', "");
}

void test_an_empty_color_reports_none(void)
{
    expectSymbol("B", "", "B=3:", '3', "");
}

void test_an_overlong_color_is_cut_and_terminated(void)
{
    expectSymbol("B", "", "B=3:TURQUOISE", '3', "TURQUOI");
}

void test_no_match_reports_no_symbol(void)
{
    expectSymbol("C", "", "B=3:RED", '\0', "");
    expectSymbol("B", "", "", '\0', "");
    expectSymbol(nullptr, nullptr, nullptr, '\0', "");
}

// 255 bytes is the most Config::platformSymbolMap can hold.
void test_the_last_entry_of_a_full_map_matches(void)
{
    const char* last = ",B=3:PURPLE";
    char map[256];
    memset(map, 'x', sizeof(map));
    strcpy(map + 255 - strlen(last), last);
    TEST_ASSERT_EQUAL_size_t(255, strlen(map));
    expectSymbol("B", "", map, '3', "PURPLE");
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_an_entry_without_a_color_reports_none);
    RUN_TEST(test_an_entry_with_a_color_reports_it);
    RUN_TEST(test_a_stop_id_entry_keeps_its_own_colon);
    RUN_TEST(test_matching_ignores_case);
    RUN_TEST(test_a_platform_entry_wins_over_an_earlier_stop_id_entry);
    RUN_TEST(test_an_entry_with_an_invalid_arrow_is_skipped);
    RUN_TEST(test_an_empty_color_reports_none);
    RUN_TEST(test_an_overlong_color_is_cut_and_terminated);
    RUN_TEST(test_no_match_reports_no_symbol);
    RUN_TEST(test_the_last_entry_of_a_full_map_matches);
    return UNITY_END();
}
