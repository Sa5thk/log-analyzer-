#pragma once
// Analyzer.h - statistics, sorting, grouping and anomaly detection on a set of entry ids.
#include "LogDatabase.h"

#include <array>
#include <string>
#include <utility>
#include <vector>

enum class SortKey { Time, Level, Module, Length };

struct SummaryStats {
    std::size_t total = 0;
    std::array<std::size_t, LogDatabase::kLevelCount> perLevel{};
    std::vector<std::pair<std::string, std::size_t>> perModule;   // sorted by count desc
    std::int64_t firstMs = 0, lastMs = 0;
};

struct TopMessage {
    std::string pattern;      // message with digits replaced by '#'
    std::size_t count = 0;
    std::size_t firstId = 0, lastId = 0;
};

struct Burst {
    std::int64_t startMs = 0, endMs = 0;
    std::size_t count = 0;
};

SummaryStats summarize(const LogDatabase& db, const std::vector<std::size_t>& ids);

// "Connection timeout after 5023 ms" -> "Connection timeout after # ms"
std::string normalizeMessage(const std::string& message);

// Most frequent message patterns (hash map + partial_sort: O(n + k log m)).
std::vector<TopMessage> topMessages(const LogDatabase& db, const std::vector<std::size_t>& ids, std::size_t n);

// Counts per time bucket (bucketMs = 1000 for seconds, 60000 for minutes, ...).
std::vector<std::pair<std::int64_t, std::size_t>> histogram(const LogDatabase& db,
                                                            const std::vector<std::size_t>& ids,
                                                            std::int64_t bucketMs);

// Sliding-window (two pointers, O(n)) detection of "N or more entries within W ms".
std::vector<Burst> detectBursts(const LogDatabase& db, const std::vector<std::size_t>& ids,
                                std::int64_t windowMs, std::size_t threshold);

// Sorts ids by key. If limit > 0 only the first `limit` positions are guaranteed
// sorted (std::partial_sort, O(n log limit)).
void sortIds(const LogDatabase& db, std::vector<std::size_t>& ids, SortKey key, bool descending,
             std::size_t limit);
