#include "LogParser.h"

#include <cctype>
#include <fstream>
#include <vector>

namespace {

bool digits(const std::string& s, std::size_t pos, std::size_t n, int& out) {
    if (pos + n > s.size()) return false;
    int v = 0;
    for (std::size_t i = 0; i < n; ++i) {
        char c = s[pos + i];
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    out = v;
    return true;
}

void skipSpaces(const std::string& s, std::size_t& pos) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t')) ++pos;
}

}  // namespace

bool parseLogLine(const std::string& s, std::int64_t& ts, Level& level,
                  std::string& module, std::string& message) {
    if (s.size() < 19) return false;
    int y, mo, d, h, mi, sec, ms = 0;
    if (!(digits(s, 0, 4, y) && digits(s, 5, 2, mo) && digits(s, 8, 2, d) &&
          digits(s, 11, 2, h) && digits(s, 14, 2, mi) && digits(s, 17, 2, sec)))
        return false;
    if (s[4] != '-' || s[7] != '-' || (s[10] != ' ' && s[10] != 'T') || s[13] != ':' || s[16] != ':')
        return false;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || sec > 60) return false;

    std::size_t pos = 19;
    if (pos < s.size() && s[pos] == '.') {          // optional fractional seconds
        ++pos;
        int n = 0;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
            if (n < 3) { ms = ms * 10 + (s[pos] - '0'); ++n; }
            ++pos;
        }
        while (n < 3) { ms *= 10; ++n; }
    }

    skipSpaces(s, pos);
    if (pos >= s.size() || s[pos] != '[') return false;
    std::size_t close = s.find(']', pos);
    if (close == std::string::npos) return false;
    level = levelFromString(s.substr(pos + 1, close - pos - 1));
    if (level == Level::Unknown) return false;
    pos = close + 1;

    skipSpaces(s, pos);
    module = "general";
    if (pos < s.size() && s[pos] == '[') {          // optional [module]
        close = s.find(']', pos);
        if (close != std::string::npos) {
            module = s.substr(pos + 1, close - pos - 1);
            pos = close + 1;
        }
    }
    skipSpaces(s, pos);
    message = s.substr(pos);
    ts = toEpochMillis(y, mo, d, h, mi, sec, ms);
    return true;
}

bool loadLogFile(const std::string& path, LogDatabase& db, ParseStats& stats) {
    std::ifstream in;
    std::vector<char> buffer(1 << 20);                         // 1 MiB read buffer
    in.rdbuf()->pubsetbuf(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    in.open(path, std::ios::in | std::ios::binary);
    if (!in) return false;

    in.seekg(0, std::ios::end);
    std::streamoff fileSize = in.tellg();
    in.seekg(0, std::ios::beg);
    if (fileSize > 0) db.reserve(static_cast<std::size_t>(fileSize) / 100 + 16);   // ~100 bytes/line guess

    std::string line, module, message;
    line.reserve(512);
    while (std::getline(in, line)) {
        ++stats.totalLines;
        stats.bytesRead += line.size() + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();

        std::int64_t ts;
        Level level;
        if (parseLogLine(line, ts, level, module, message)) {
            db.addEntry(stats.totalLines, ts, level, module, std::move(message));
            message.clear();
            ++stats.parsedEntries;
        } else if (!line.empty() && !db.empty()) {
            db.appendToLast(line);
            ++stats.continuationLines;
        } else if (!line.empty()) {
            ++stats.skippedLines;
        }
    }
    return true;
}
