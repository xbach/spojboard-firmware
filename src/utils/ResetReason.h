#ifndef RESET_REASON_H
#define RESET_REASON_H

// Why the chip restarted, in words, and whether that was a fault.
// No Arduino headers here: test/test_resetreason runs this on the desktop.

// Same names and numbers as esp_reset_reason_t. ResetReason.cpp checks each one
// in the firmware build, so this copy cannot differ from the real values.
enum class ResetReason : int
{
    Unknown = 0,
    PowerOn = 1,
    External = 2,
    Software = 3,
    Panic = 4,
    InterruptWatchdog = 5,
    TaskWatchdog = 6,
    OtherWatchdog = 7,
    DeepSleep = 8,
    Brownout = 9,
    Sdio = 10,
    Usb = 11,
    Jtag = 12,
    Efuse = 13,
    PowerGlitch = 14,
    CpuLockup = 15,
};

// True for a restart that nobody asked for. An unknown reason counts as a fault:
// the ESP32-S3 reports power and clock glitches as unknown.
bool isAbnormalReset(ResetReason reason);

// Short text for the panel and the web page. Never null.
const char* resetReasonText(ResetReason reason);

#ifndef UNIT_TEST
// The reason for the last restart. It does not change while the board runs.
ResetReason currentResetReason();
#endif

#endif // RESET_REASON_H
