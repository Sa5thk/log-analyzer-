#include "LogEntry.h"

#include <cctype>
#include <cstdio>

const char* levelToString(Level level) {
    switch (level) {
        case Level::Trace: return "TRACE";
        case Level::Debug: return "DEBUG";
        case Level::Info:  return "INFO";
        case Level::Warn:  return "WARN";
        case Level::Error: return "ERROR";
        case Level::Fatal: return "FATAL";
        default:           return "UNKNOWN";
    }
}

Level levelFromString(const std::string& text) {
    std::string u;
    u.reserve(text.size());
    for (char c : text) u.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    if (u == "TRACE") return Level::Trace;
    if (u == "DEBUG") return Level::Debug;
    if (u == "INFO")  return Level::Info;
    if (u == "WARN" || u == "WARNING") return Level::Warn;
    if (u == "ERROR" || u == "ERR")    return Level::Error;
    if (u == "FATAL" || u == "CRITICAL") return Level::Fatal;
    return Level::Unknown;
}

// ---- civil date <-> day number (Howard Hinnant's public-domain algorithms) ----
static std::int64_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

static void civilFromDays(std::int64_t z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe + era * 400);
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);
}

std::int64_t toEpochMillis(int year, int month, int day,
                           int hour, int minute, int second, int millis) {
    std::int64_t days = daysFromCivil(year, static_cast<unsigned>(month), static_cast<unsigned>(day));
    return days * 86400000LL + hour * 3600000LL + minute * 60000LL + second * 1000LL + millis;
}

std::string formatTimestamp(std::int64_t ms) {
    std::int64_t days = ms / 86400000LL;
    std::int64_t rem = ms % 86400000LL;
    if (rem < 0) { rem += 86400000LL; --days; }
    int y; unsigned m, d;
    civilFromDays(days, y, m, d);
    int h = static_cast<int>(rem / 3600000); rem %= 3600000;
    int mi = static_cast<int>(rem / 60000);  rem %= 60000;
    int s = static_cast<int>(rem / 1000);
    int msec = static_cast<int>(rem % 1000);
    char buf[48];
    std::snprintf(buf, sizeof buf, "%04d-%02u-%02u %02d:%02d:%02d.%03d", y, m, d, h, mi, s, msec);
    return buf;
}

bool parseTimestamp(const std::string& text, std::int64_t& out) {
    std::string t = text;
    for (char& c : t) if (c == 'T') c = ' ';
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, ms = 0;
    int n = std::sscanf(t.c_str(), "%d-%d-%d %d:%d:%d.%d", &y, &mo, &d, &h, &mi, &s, &ms);
    if (n != 3 && n != 6 && n != 7) return false;
    if (n < 7) ms = 0;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 ||
        mi < 0 || mi > 59 || s < 0 || s > 60 || ms < 0 || ms > 999) return false;
    out = toEpochMillis(y, mo, d, h, mi, s, ms);
    return true;
}
