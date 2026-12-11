#pragma once
// Filter.h - combines several conditions (AND) and evaluates them either
// with the indexes (fast) or with a plain linear scan (baseline for comparison).
#include "LogDatabase.h"

#include <optional>
#include <string>
#include <vector>

struct FilterCriteria {
    std::optional<Level> level;            // exactly this level
    std::optional<Level> minLevel;         // this level or more severe
    std::optional<std::string> module;     // exact module name
    std::vector<std::string> keywords;     // every word must appear in the message (AND)
    std::optional<std::string> grep;       // case-insensitive substring of the message
    std::optional<std::int64_t> fromMs;    // inclusive
    std::optional<std::int64_t> toMs;      // inclusive
};

// Returns matching entry ids in ascending order (= chronological order).
std::vector<std::size_t> applyFilter(const LogDatabase& db, const FilterCriteria& criteria, bool useIndex);
