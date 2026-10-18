#pragma once

#include <filesystem>
#include <string_view>

namespace destillator::sys {

/// Woher die Systemzeit stammt.
enum class TimeSource { Ntp, Rtc, Local };

struct TimeStatus {
    TimeSource source = TimeSource::Local;
    bool rtcPresent = false;

    /// Nur per NTP abgeglichene Zeit gilt als verlässlich.
    [[nodiscard]] bool synchronized() const { return source == TimeSource::Ntp; }
};

std::string_view toString(TimeSource s);

/// Ermittelt den Zeitstatus. NTP-Abgleich: Markierungsdatei von systemd-timesyncd;
/// RTC: ein Gerät unter /sys/class/rtc (Pi 2B hat ab Werk keine Echtzeituhr).
TimeStatus readTimeStatus(
    const std::filesystem::path& syncFlag = "/run/systemd/timesync/synchronized",
    const std::filesystem::path& rtc = "/sys/class/rtc/rtc0");

}  // namespace destillator::sys
