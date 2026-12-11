#pragma once
// LogParser.h - turns text lines into LogEntry objects.
//
// Expected line format:
//   YYYY-MM-DD HH:MM:SS[.mmm] [LEVEL] [module] message text...
// Lines that do not start with a valid timestamp (e.g. stack-trace lines) are
// appended to the previous entry as continuation lines.
#include "LogDatabase.h"

#include <string>

struct ParseStats {
    std::size_t totalLines = 0;
    std::size_t parsedEntries = 0;
    std::size_t continuationLines = 0;
    std::size_t skippedLines = 0;     // unparseable lines before the first valid entry
    std::size_t bytesRead = 0;
};

bool parseLogLine(const std::string& line, std::int64_t& timestampMs, Level& level,
                  std::string& module, std::string& message);

// Streams the file line by line (never loads the whole file as one string).
bool loadLogFile(const std::string& path, LogDatabase& db, ParseStats& stats);
