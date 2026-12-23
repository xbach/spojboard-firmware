#ifndef SYSTEM_TAB_H
#define SYSTEM_TAB_H

#include "../../../config/AppConfig.h"
#include <WString.h>

// Figures that help to find the cause of a crash.
struct SystemHealth
{
    const char* restartReason;
    size_t minFreeHeap;     // Lowest free memory since the start, in bytes
    size_t fetchStackPeak;  // Most stack the API fetch task has used, in bytes
    size_t fetchStackTotal; // Stack size of that task, 0 if it does not run
};

/**
 * Build the System tab HTML content
 * @param config Pointer to configuration structure
 * @param apModeActive Whether device is in AP mode
 * @param freeHeap Free heap memory in bytes
 * @param health Restart reason and memory figures
 * @param stopName Current stop name (if available)
 * @param departureCount Number of cached departures
 * @return HTML string for system tab
 */
String buildSystemTab(const Config* config, bool apModeActive, size_t freeHeap, const SystemHealth& health,
                      const char* stopName, int departureCount);

#endif // SYSTEM_TAB_H
