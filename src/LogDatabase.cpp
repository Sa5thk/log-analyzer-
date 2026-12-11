#include "LogDatabase.h"

#include <algorithm>
#include <cctype>
#include <limits>

std::vector<std::string> tokenize(const std::string& text) {
    std::vector<std::string> tokens;
    std::string cur;
    auto flush = [&]() {
        if (!cur.empty() && cur.size() <= 64) tokens.push_back(cur);
        cur.clear();
    };
    for (char ch : text) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c)) cur.push_back(static_cast<char>(std::tolower(c)));
        else flush();
    }
    flush();
    return tokens;
}

void LogDatabase::addEntry(std::size_t lineNo, std::int64_t ts, Level level,
                           const std::string& module, std::string message) {
    // String interning: each distinct module name is stored once (hash table lookup).
    std::uint32_t mid;
    auto it = moduleIds_.find(module);
    if (it == moduleIds_.end()) {
        mid = static_cast<std::uint32_t>(modules_.size());
        modules_.push_back(module);
        moduleIds_.emplace(module, mid);
    } else {
        mid = it->second;
    }
    LogEntry e;
    e.id = entries_.size();
    e.lineNo = lineNo;
    e.timestampMs = ts;
    e.level = level;
    e.moduleId = mid;
    e.message = std::move(message);
    entries_.push_back(std::move(e));
}

void LogDatabase::appendToLast(const std::string& line) {
    if (entries_.empty()) return;
    entries_.back().message.push_back('\n');
    entries_.back().message += line;
}

void LogDatabase::buildIndexes() {
    auto byTime = [](const LogEntry& a, const LogEntry& b) { return a.timestampMs < b.timestampMs; };
    // Real logs are often slightly out of order (multi-threaded writers, merged files).
    // stable_sort keeps original file order for equal timestamps.
    if (!std::is_sorted(entries_.begin(), entries_.end(), byTime))
        std::stable_sort(entries_.begin(), entries_.end(), byTime);

    for (auto& v : byLevel_) v.clear();
    byModule_.assign(modules_.size(), {});
    keyword_.clear();

    for (std::size_t i = 0; i < entries_.size(); ++i) {
        LogEntry& e = entries_[i];
        e.id = i;
        byLevel_[static_cast<std::size_t>(e.level)].push_back(i);
        byModule_[e.moduleId].push_back(i);
        for (const std::string& tok : tokenize(e.message)) {
            auto& posting = keyword_[tok];
            if (posting.empty() || posting.back() != i) posting.push_back(i);   // de-duplicate
        }
    }
}

bool LogDatabase::findModule(const std::string& name, std::uint32_t& id) const {
    auto it = moduleIds_.find(name);
    if (it == moduleIds_.end()) return false;
    id = it->second;
    return true;
}

const std::vector<std::size_t>* LogDatabase::byKeyword(const std::string& w) const {
    auto it = keyword_.find(w);
    return it == keyword_.end() ? nullptr : &it->second;
}

std::pair<std::size_t, std::size_t> LogDatabase::timeRange(std::int64_t fromMs, std::int64_t toMs) const {
    // Binary search on the time-sorted vector: O(log n)
    auto lo = std::lower_bound(entries_.begin(), entries_.end(), fromMs,
                               [](const LogEntry& e, std::int64_t t) { return e.timestampMs < t; });
    auto hi = std::upper_bound(lo, entries_.end(), toMs,
                               [](std::int64_t t, const LogEntry& e) { return t < e.timestampMs; });
    return {static_cast<std::size_t>(lo - entries_.begin()),
            static_cast<std::size_t>(hi - entries_.begin())};
}

std::size_t LogDatabase::estimatedBytes() const {
    std::size_t bytes = entries_.capacity() * sizeof(LogEntry);
    for (const auto& e : entries_)
        if (e.message.capacity() > 15) bytes += e.message.capacity() + 1;   // beyond SSO buffer
    for (const auto& v : byLevel_) bytes += v.capacity() * sizeof(std::size_t);
    for (const auto& v : byModule_) bytes += v.capacity() * sizeof(std::size_t);
    for (const auto& kv : keyword_) {
        bytes += kv.first.capacity() + kv.second.capacity() * sizeof(std::size_t);
        bytes += 64;                                  // node + vector header overhead (approx.)
    }
    bytes += keyword_.bucket_count() * sizeof(void*);
    return bytes;
}
