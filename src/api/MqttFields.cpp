#include "MqttFields.h"

#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>

bool readTextField(JsonObjectConst item, const char* fieldName, char* out, size_t outSize)
{
    JsonVariantConst value = item[fieldName];

    if (value.is<long long>())
    {
        snprintf(out, outSize, "%lld", value.as<long long>());
    }
    else
    {
        snprintf(out, outSize, "%s", value | "");
    }

    return out[0] != '\0';
}

// Reads the whole part of a string that holds only a decimal number: "5", "+5", "5.7".
// Counts digit by digit, so a string of any length needs no extra memory.
static bool readWholePart(const JsonString& text, long long& number)
{
    static const char DIGITS[] = "0123456789";
    const char* p = text.c_str();
    const bool negative = (*p == '-');
    if (*p == '+' || *p == '-')
    {
        p++;
    }

    size_t digits = strspn(p, DIGITS);
    number = 0;
    for (const char* end = p + digits; p < end; p++)
    {
        if (number <= INT_MAX) // above that it is out of range already
        {
            number = number * 10 + (*p - '0');
        }
    }
    if (negative)
    {
        number = -number;
    }

    if (*p == '.')
    {
        p++;
        const size_t decimals = strspn(p, DIGITS);
        digits += decimals;
        p += decimals;
    }
    return digits > 0 && p == text.c_str() + text.size();
}

bool readIntField(JsonObjectConst item, const char* fieldName, int minValue, int maxValue, int& out)
{
    out = 0;

    JsonVariantConst value = item[fieldName];
    double number;

    if (value.is<double>()) // every JSON number, with or without decimals
    {
        number = trunc(value.as<double>());
    }
    else if (value.is<const char*>())
    {
        long long wholePart;
        if (!readWholePart(value.as<JsonString>(), wholePart))
        {
            return false;
        }
        number = (double)wholePart;
    }
    else
    {
        return false;
    }

    if (!(number >= minValue && number <= maxValue))
    {
        return false;
    }

    out = (int)number;
    return true;
}
