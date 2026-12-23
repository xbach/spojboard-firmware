#ifndef PLATFORMSYMBOL_H
#define PLATFORMSYMBOL_H

// Platform-to-arrow matching. No Arduino headers, so that
// test/test_platformsymbol can build it on the desktop.

struct PlatformSymbol
{
    char glyph;    // '1'-'8', or '\0' if nothing matched
    char color[8]; // Color name as stored, or "" if the entry has none
};

/**
 * Find the arrow for a departure in Config::platformSymbolMap
 * Platform values are matched first, then stop IDs ("ID:" entries). Both ignore case.
 * An entry whose arrow is not 1-8 is skipped.
 *
 * @param platform Platform value (null or empty: no platform match)
 * @param stopId Stop ID (null or empty: no stop ID match)
 * @param symbolMap Configuration string (format: "B=3:RED,ID:U693Z2P=7", the color is optional)
 * @return Arrow and color name. The name is not validated: see parseColorName()
 */
PlatformSymbol findPlatformSymbol(const char* platform, const char* stopId, const char* symbolMap);

#endif // PLATFORMSYMBOL_H
