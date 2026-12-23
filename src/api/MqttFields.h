#ifndef MQTTFIELDS_H
#define MQTTFIELDS_H

// Reading the text and number fields of an MQTT departure. No Arduino headers, so that
// test/test_mqttfields can build it on the desktop.

#include <ArduinoJson.h>

#include <cstddef>

/**
 * Copy a field of a departure as text
 * Text is copied unchanged and a whole number is written as text (22 -> "22").
 * Every other value counts as a missing field: null, true, false, a number with
 * a decimal point or an exponent, an object and an array.
 *
 * @param item Departure (null, for example because the list item is not an object: no fields)
 * @param fieldName Field name from the settings
 * @param out Output buffer: always terminated, "" if the field is missing, cut if the value is too long
 * @param outSize Size of the output buffer
 * @return true if the field has a value, false if it is missing or empty
 */
bool readTextField(JsonObjectConst item, const char* fieldName, char* out, size_t outSize);

/**
 * Read a field of a departure as a whole number
 * Accepted: a number, and a string that holds only a number without an exponent
 * ("5", "+5", "5.7"). The decimals are dropped (5.7 and "5.7" -> 5).
 * Every other value counts as a missing field: null, true, false, other text, an
 * object, an array and a number outside minValue..maxValue.
 *
 * @param item Departure (null, for example because the list item is not an object: no fields)
 * @param fieldName Field name from the settings
 * @param minValue Smallest usable value
 * @param maxValue Largest usable value
 * @param out The number, 0 if the field is missing
 * @return true if the field has a usable value, false if it counts as missing
 */
bool readIntField(JsonObjectConst item, const char* fieldName, int minValue, int maxValue, int& out);

#endif // MQTTFIELDS_H
