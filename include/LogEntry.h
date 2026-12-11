#pragma once
// LogEntry.h - core data types and time/level helpers.
#include <cstddef>
#include <cstdint>
#include <string>

enum class Level : std::uint8_t { Trace, Debug, Info, Warn, Error, Fatal, Unknown };

const char* levelToString(Level level);
Level levelFromString(const std::string& text);   // case-insensitive, Unknown on failure

// All timestamps are milliseconds since the Unix epoch, interpreted as UTC.
std::int64_t toEpochMillis(int year, int month, int day,
                           int hour, int minute, int second, int millis);
std::string formatTimestamp(std::int64_t epochMs);          // "YYYY-MM-DD HH:MM:SS.mmm"
// Accepts "YYYY-MM-DD", "YYYY-MM-DD HH:MM:SS" or "YYYY-MM-DD HH:MM:SS.mmm"
bool parseTimestamp(const std::string& text, std::int64_t& epochMs);

struct LogEntry {
    std::size_t   id = 0;            // position in the time-sorted entry vector
    std::size_t   lineNo = 0;        // 1-based line number in the source file
    std::int64_t  timestampMs = 0;
    Level         level = Level::Unknown;
    std::uint32_t moduleId = 0;      // index into LogDatabase::modules() (interned string)
    std::string   message;           // may contain '\n' for stack-trace continuation lines
};
