#include "ResetReason.h"

bool isAbnormalReset(ResetReason reason)
{
    switch (reason)
    {
    case ResetReason::PowerOn:
    case ResetReason::External:
    case ResetReason::Software:
    case ResetReason::DeepSleep:
    // Started from outside: by a computer on the USB port, a debugger or a host chip.
    case ResetReason::Usb:
    case ResetReason::Jtag:
    case ResetReason::Sdio:
        return false;
    default:
        return true;
    }
}

const char* resetReasonText(ResetReason reason)
{
    switch (reason)
    {
    case ResetReason::PowerOn:
        return "power on";
    case ResetReason::External:
        return "reset button";
    case ResetReason::Software:
        return "software restart";
    case ResetReason::Panic:
        return "crash";
    case ResetReason::InterruptWatchdog:
        return "interrupt watchdog";
    case ResetReason::TaskWatchdog:
        return "task watchdog";
    case ResetReason::OtherWatchdog:
        return "watchdog";
    case ResetReason::DeepSleep:
        return "deep sleep";
    case ResetReason::Brownout:
        return "low voltage";
    case ResetReason::Sdio:
        return "SDIO reset";
    case ResetReason::Usb:
        return "USB reset";
    case ResetReason::Jtag:
        return "JTAG reset";
    case ResetReason::Efuse:
        return "eFuse error";
    case ResetReason::PowerGlitch:
        return "power glitch";
    case ResetReason::CpuLockup:
        return "CPU lockup";
    default:
        return "unknown";
    }
}

#ifndef UNIT_TEST
#include <esp_system.h>

// The build stops here if the core renumbers a reason (static_assert) or adds
// one (-Wswitch, there is no default). Then update the enum and both functions.
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wswitch"
#define SAME_VALUE(theirs, ours)                                                                                       \
    case theirs:                                                                                                       \
        static_assert(static_cast<int>(theirs) == static_cast<int>(ResetReason::ours), #theirs " has a new value");    \
        break

ResetReason currentResetReason()
{
    const esp_reset_reason_t reason = esp_reset_reason();
    switch (reason)
    {
        SAME_VALUE(ESP_RST_UNKNOWN, Unknown);
        SAME_VALUE(ESP_RST_POWERON, PowerOn);
        SAME_VALUE(ESP_RST_EXT, External);
        SAME_VALUE(ESP_RST_SW, Software);
        SAME_VALUE(ESP_RST_PANIC, Panic);
        SAME_VALUE(ESP_RST_INT_WDT, InterruptWatchdog);
        SAME_VALUE(ESP_RST_TASK_WDT, TaskWatchdog);
        SAME_VALUE(ESP_RST_WDT, OtherWatchdog);
        SAME_VALUE(ESP_RST_DEEPSLEEP, DeepSleep);
        SAME_VALUE(ESP_RST_BROWNOUT, Brownout);
        SAME_VALUE(ESP_RST_SDIO, Sdio);
        SAME_VALUE(ESP_RST_USB, Usb);
        SAME_VALUE(ESP_RST_JTAG, Jtag);
        SAME_VALUE(ESP_RST_EFUSE, Efuse);
        SAME_VALUE(ESP_RST_PWR_GLITCH, PowerGlitch);
        SAME_VALUE(ESP_RST_CPU_LOCKUP, CpuLockup);
    }
    return static_cast<ResetReason>(reason);
}

#undef SAME_VALUE
#pragma GCC diagnostic pop
#endif // UNIT_TEST
