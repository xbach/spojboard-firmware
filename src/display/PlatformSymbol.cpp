#include "PlatformSymbol.h"

#include <cstring>
#include <strings.h>

static const char STOP_ID_PREFIX[] = "ID:";
static const size_t STOP_ID_PREFIX_LEN = sizeof(STOP_ID_PREFIX) - 1;

// One pass over the map: either the "ID:" entries or all the others.
static bool findEntry(const char* wanted, bool stopIdEntries, const char* symbolMap, PlatformSymbol& symbol)
{
    if (!wanted || wanted[0] == '\0')
        return false;

    const char* entry = symbolMap;
    while (*entry != '\0')
    {
        const size_t entryLen = strcspn(entry, ",");
        const char* entryEnd = entry + entryLen;
        const char* equals = static_cast<const char*>(memchr(entry, '=', entryLen));

        if (equals)
        {
            const char* key = entry;
            size_t keyLen = equals - entry;
            const bool isStopId = keyLen >= STOP_ID_PREFIX_LEN && strncmp(key, STOP_ID_PREFIX, STOP_ID_PREFIX_LEN) == 0;
            if (isStopId)
            {
                key += STOP_ID_PREFIX_LEN;
                keyLen -= STOP_ID_PREFIX_LEN;
            }

            const char* value = equals + 1;
            if (isStopId == stopIdEntries && strlen(wanted) == keyLen && strncasecmp(wanted, key, keyLen) == 0 &&
                value[0] >= '1' && value[0] <= '8')
            {
                symbol.glyph = value[0];

                // Look for the color after the '=': an "ID:" key has a colon of its own.
                const char* colon = static_cast<const char*>(memchr(value, ':', entryEnd - value));
                if (colon)
                {
                    size_t colorLen = entryEnd - (colon + 1);
                    if (colorLen > sizeof(symbol.color) - 1)
                        colorLen = sizeof(symbol.color) - 1;
                    memcpy(symbol.color, colon + 1, colorLen);
                    symbol.color[colorLen] = '\0';
                }
                return true;
            }
        }

        entry = (*entryEnd == ',') ? entryEnd + 1 : entryEnd;
    }

    return false;
}

PlatformSymbol findPlatformSymbol(const char* platform, const char* stopId, const char* symbolMap)
{
    PlatformSymbol symbol = {'\0', ""};
    if (!symbolMap)
        return symbol;

    if (!findEntry(platform, false, symbolMap, symbol))
        findEntry(stopId, true, symbolMap, symbol);
    return symbol;
}
