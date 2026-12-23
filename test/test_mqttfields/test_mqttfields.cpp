// Text and number fields of an MQTT departure (TA-0382). The message comes from
// the user's own server, so a field can hold any JSON type. This suite pins which
// types are used as text or as a number, that all others count as a missing
// field, and that text output is always terminated.
#include <unity.h>

#include <climits>
#include <cstring>

#include "../../src/api/MqttFields.h"
#include "../../src/api/MqttFields.cpp"

// Reads field "f" of the given JSON object into a buffer of the size of
// Departure::line and Departure::platform.
static void expectField(const char* json, bool found, const char* text)
{
    StaticJsonDocument<512> doc;
    TEST_ASSERT_FALSE_MESSAGE(deserializeJson(doc, json), json);

    char out[8];
    memset(out, 'x', sizeof(out));
    TEST_ASSERT_EQUAL_MESSAGE(found, readTextField(doc.as<JsonObjectConst>(), "f", out, sizeof(out)), json);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(text, out, json);
}

void test_text_is_copied_unchanged(void)
{
    expectField("{\"f\":\"S9\"}", true, "S9");
    expectField("{\"f\":\" (22) \"}", true, " (22) ");
    expectField("{\"f\":\"%d%s\"}", true, "%d%s");
}

void test_empty_text_counts_as_missing(void)
{
    expectField("{\"f\":\"\"}", false, "");
}

void test_a_missing_field_is_reported(void)
{
    expectField("{\"other\":\"22\"}", false, "");
}

void test_null_counts_as_missing(void)
{
    expectField("{\"f\":null}", false, "");
}

void test_booleans_count_as_missing(void)
{
    expectField("{\"f\":true}", false, "");
    expectField("{\"f\":false}", false, "");
}

void test_objects_and_arrays_count_as_missing(void)
{
    expectField("{\"f\":{\"name\":\"22\"}}", false, "");
    expectField("{\"f\":[\"22\"]}", false, "");
}

void test_a_whole_number_becomes_text(void)
{
    expectField("{\"f\":22}", true, "22");
    expectField("{\"f\":0}", true, "0");
    expectField("{\"f\":-1}", true, "-1");
}

// 22.0 is not a line name, and there is no right number of decimals to show.
void test_a_number_with_a_decimal_point_counts_as_missing(void)
{
    expectField("{\"f\":22.5}", false, "");
    expectField("{\"f\":22.0}", false, "");
}

void test_long_text_is_cut_and_terminated(void)
{
    expectField("{\"f\":\"1234567\"}", true, "1234567");
    expectField("{\"f\":\"12345678\"}", true, "1234567");
}

// 1767225600 needs more than 7 characters, 4294967296 more than 32 bits.
void test_a_long_number_is_cut_and_terminated(void)
{
    expectField("{\"f\":1767225600}", true, "1767225");
    expectField("{\"f\":4294967296}", true, "4294967");
}

// An item of the departures list can be something other than an object.
void test_an_item_that_is_not_an_object_has_no_fields(void)
{
    StaticJsonDocument<512> doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, "[22,\"22\",null,[\"f\"]]"));
    for (JsonObjectConst item : doc.as<JsonArrayConst>())
    {
        char out[8] = "x";
        TEST_ASSERT_FALSE(readTextField(item, "f", out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING("", out);
    }
}

// The field names are settings: they can be empty, and two can be equal.
void test_empty_and_equal_field_names(void)
{
    StaticJsonDocument<512> doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, "{\"f\":22}"));
    JsonObjectConst item = doc.as<JsonObjectConst>();

    char first[8];
    char second[64];
    TEST_ASSERT_FALSE(readTextField(item, "", first, sizeof(first)));
    TEST_ASSERT_EQUAL_STRING("", first);

    TEST_ASSERT_TRUE(readTextField(item, "f", first, sizeof(first)));
    TEST_ASSERT_TRUE(readTextField(item, "f", second, sizeof(second)));
    TEST_ASSERT_EQUAL_STRING("22", first);
    TEST_ASSERT_EQUAL_STRING("22", second);
}

// The limits that MqttAPI uses for the two number fields.
static const int ETA_MIN = 0;
static const int ETA_MAX = INT_MAX / 60;
static const int DEP_MIN = 1;
static const int DEP_MAX = INT_MAX;

// Reads field "f" of a departure whose "f" has the given JSON value.
static void expectInt(const char* value, int minValue, int maxValue, bool found, int number)
{
    char json[128];
    snprintf(json, sizeof(json), "{\"f\":%s}", value);
    StaticJsonDocument<512> doc;
    TEST_ASSERT_FALSE_MESSAGE(deserializeJson(doc, json), json);

    int out = 77;
    TEST_ASSERT_EQUAL_MESSAGE(found, readIntField(doc.as<JsonObjectConst>(), "f", minValue, maxValue, out), json);
    TEST_ASSERT_EQUAL_INT_MESSAGE(number, out, json);
}

static void expectEta(const char* value, int number)
{
    expectInt(value, ETA_MIN, ETA_MAX, true, number);
}

static void expectNoEta(const char* value)
{
    expectInt(value, ETA_MIN, ETA_MAX, false, 0);
}

static void expectDep(const char* value, int number)
{
    expectInt(value, DEP_MIN, DEP_MAX, true, number);
}

static void expectNoDep(const char* value)
{
    expectInt(value, DEP_MIN, DEP_MAX, false, 0);
}

void test_int_whole_numbers_are_read(void)
{
    expectEta("5", 5);
    expectEta("0", 0);
    expectDep("1767225600", 1767225600);
}

void test_int_strings_with_only_a_whole_number_are_read(void)
{
    expectEta("\"5\"", 5);
    expectEta("\"0\"", 0);
    expectEta("\"+5\"", 5);
    expectEta("\"05\"", 5);
    expectDep("\"1767225600\"", 1767225600);
}

// Home Assistant templates can produce 5.0.
void test_int_decimals_of_a_number_are_dropped(void)
{
    expectEta("5.0", 5);
    expectEta("5.7", 5);
    expectEta("0.5", 0);
    expectEta("-0.5", 0);
    expectEta("5e0", 5);
    expectDep("1767225600.0", 1767225600);
    expectDep("1767225600.9", 1767225600);
}

void test_int_decimals_of_a_string_are_dropped(void)
{
    expectEta("\"5.0\"", 5);
    expectEta("\"5.7\"", 5);
    expectEta("\"+5.7\"", 5);
    expectEta("\"0.5\"", 0);
    expectEta("\"-0.5\"", 0);
    expectDep("\"1767225600.0\"", 1767225600);
    expectDep("\"1767225600.9\"", 1767225600);
}

void test_int_strings_of_many_digits(void)
{
    expectEta("\"0.99999999999999999999\"", 0); // dropped, not rounded up
    expectEta("\"00000000000000000000000005\"", 5);
    expectNoEta("\"18446744073709551621\""); // 2^64 + 5
    expectNoDep("\"99999999999999999999999999999999999999999999999999\"");
}

void test_int_negative_numbers_are_not_usable(void)
{
    expectNoEta("\"-1.5\"");
    expectNoEta("-1");
    expectNoEta("\"-1\"");
    expectNoEta("-1.5");
    expectNoDep("-1");
}

void test_int_zero_is_not_a_departure_time(void)
{
    expectNoDep("0");
    expectNoDep("\"0\"");
    expectNoDep("0.5");
}

void test_int_other_text_counts_as_missing(void)
{
    expectNoEta("\"\"");
    expectNoEta("\"abc\"");
    expectNoEta("\"5 min\"");
    expectNoEta("\" 5\"");
    expectNoEta("\"5 \"");
    expectNoEta("\"-\"");
    expectNoEta("\" \"");
    expectNoEta("\"5.0x\"");
    expectNoEta("\"5.0.0\"");
    expectNoEta("\"5,0\"");
    expectNoEta("\" 5.0\"");
    expectNoEta("\".\"");
    expectNoEta("\"nan\"");
    expectNoEta("\"inf\"");
    expectNoEta("\"-inf\"");
    expectNoEta("\"0x1p3\"");
    expectNoEta("\"1e1\"");
    expectNoEta("\"0x5\"");
    expectNoEta("\"5\\u0000abc\"");
    expectNoDep("\"unknown\"");
    expectNoDep("\"2026-01-01T00:00:00\"");
}

void test_int_other_types_count_as_missing(void)
{
    for (const char* value : {"null", "true", "false", "{}", "{\"f\":5}", "[]", "[5]"})
    {
        expectNoEta(value);
        expectNoDep(value);
    }
}

void test_int_a_missing_field_is_reported(void)
{
    StaticJsonDocument<512> doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, "[{\"other\":5},5,null]"));
    for (JsonObjectConst item : doc.as<JsonArrayConst>())
    {
        int out = 77;
        TEST_ASSERT_FALSE(readIntField(item, "f", ETA_MIN, ETA_MAX, out));
        TEST_ASSERT_EQUAL_INT(0, out);
        TEST_ASSERT_FALSE(readIntField(item, "", ETA_MIN, ETA_MAX, out));
    }
}

// 35791394 minutes is the most that fits in an int as seconds. 1767225600000 is a
// time in milliseconds, 4294967301 is 5 in its lower 32 bits.
void test_int_numbers_out_of_range_count_as_missing(void)
{
    expectEta("35791394", 35791394);
    expectNoEta("35791395");
    expectNoEta("\"35791395\"");
    expectNoEta("2147483647");
    expectDep("2147483647", 2147483647);
    expectDep("\"2147483647\"", 2147483647);

    for (const char* value : {"2147483648",
                              "\"2147483648\"",
                              "2147483648.0",
                              "\"2147483648.0\"",
                              "4294967301",
                              "\"4294967301\"",
                              "1767225600000",
                              "18446744073709551615",
                              "\"99999999999999999999\"",
                              "1e30",
                              "1e400",
                              "-1e400"})
    {
        expectNoEta(value);
        expectNoDep(value);
    }
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_text_is_copied_unchanged);
    RUN_TEST(test_empty_text_counts_as_missing);
    RUN_TEST(test_a_missing_field_is_reported);
    RUN_TEST(test_a_whole_number_becomes_text);
    RUN_TEST(test_a_number_with_a_decimal_point_counts_as_missing);
    RUN_TEST(test_null_counts_as_missing);
    RUN_TEST(test_booleans_count_as_missing);
    RUN_TEST(test_objects_and_arrays_count_as_missing);
    RUN_TEST(test_long_text_is_cut_and_terminated);
    RUN_TEST(test_a_long_number_is_cut_and_terminated);
    RUN_TEST(test_an_item_that_is_not_an_object_has_no_fields);
    RUN_TEST(test_empty_and_equal_field_names);
    RUN_TEST(test_int_whole_numbers_are_read);
    RUN_TEST(test_int_strings_with_only_a_whole_number_are_read);
    RUN_TEST(test_int_decimals_of_a_number_are_dropped);
    RUN_TEST(test_int_decimals_of_a_string_are_dropped);
    RUN_TEST(test_int_strings_of_many_digits);
    RUN_TEST(test_int_negative_numbers_are_not_usable);
    RUN_TEST(test_int_zero_is_not_a_departure_time);
    RUN_TEST(test_int_other_text_counts_as_missing);
    RUN_TEST(test_int_other_types_count_as_missing);
    RUN_TEST(test_int_a_missing_field_is_reported);
    RUN_TEST(test_int_numbers_out_of_range_count_as_missing);
    return UNITY_END();
}
