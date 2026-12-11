#pragma once
// LogDatabase.h - in-memory storage + indexes for log entries.
//
// Indexes (all built once by buildIndexes()):
//   * entries are sorted by timestamp      -> binary search for time ranges  O(log n)
//   * byLevel_   : array of posting lists   -> O(1) lookup by level
//   * byModule_  : vector indexed by module id (module name -> id via hash map)
//   * keyword_   : unordered_map<word, sorted vector<entry id>>  (inverted index)
#include "LogEntry.h"

#include <array>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Lower-cases and splits text into alphanumeric words (max 64 chars each).
std::vector<std::string> tokenize(const std::string& text);

class LogDatabase {
public:
    static constexpr std::size_t kLevelCount = 7;

    void reserve(std::size_t n) { entries_.reserve(n); }
    void addEntry(std::size_t lineNo, std::int64_t timestampMs, Level level,
                  const std::string& module, std::string message);
    void appendToLast(const std::string& continuationLine);   // multi-line entries (stack traces)
    void buildIndexes();                                       // sorts by time + builds all indexes

    std::size_t size() const { return entries_.size(); }
    bool empty() const { return entries_.empty(); }
    const std::vector<LogEntry>& entries() const { return entries_; }

    // module string pool
    const std::vector<std::string>& modules() const { return modules_; }
    const std::string& moduleName(std::uint32_t id) const { return modules_[id]; }
    bool findModule(const std::string& name, std::uint32_t& id) const;

    // index lookups (each returns a sorted list of entry ids)
    const std::vector<std::size_t>& byLevel(Level l) const { return byLevel_[static_cast<std::size_t>(l)]; }
    const std::vector<std::size_t>& byModule(std::uint32_t id) const { return byModule_[id]; }
    const std::vector<std::size_t>* byKeyword(const std::string& lowerWord) const;
    std::size_t keywordCount() const { return keyword_.size(); }

    // Entries with from <= timestamp <= to are exactly the ids in [first, second).
    std::pair<std::size_t, std::size_t> timeRange(std::int64_t fromMs, std::int64_t toMs) const;

    std::size_t estimatedBytes() const;   // rough heap usage of entries + indexes

private:
    std::vector<LogEntry> entries_;
    std::vector<std::string> modules_;
    std::unordered_map<std::string, std::uint32_t> moduleIds_;
    std::array<std::vector<std::size_t>, kLevelCount> byLevel_;
    std::vector<std::vector<std::size_t>> byModule_;
    std::unordered_map<std::string, std::vector<std::size_t>> keyword_;
};
