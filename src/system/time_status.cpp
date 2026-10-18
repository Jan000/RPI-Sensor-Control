#include "system/time_status.hpp"

namespace destillator::sys {

std::string_view toString(TimeSource s) {
    switch (s) {
        case TimeSource::Ntp:
            return "ntp";
        case TimeSource::Rtc:
            return "rtc";
        case TimeSource::Local:
            return "local";
    }
    return "local";
}

TimeStatus readTimeStatus(const std::filesystem::path& syncFlag, const std::filesystem::path& rtc) {
    std::error_code ec;
    TimeStatus s;
    s.rtcPresent = std::filesystem::exists(rtc, ec);
    if (std::filesystem::exists(syncFlag, ec)) {
        s.source = TimeSource::Ntp;
    } else if (s.rtcPresent) {
        s.source = TimeSource::Rtc;
    }
    return s;
}

}  // namespace destillator::sys
