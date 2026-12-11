#include "Filter.h"

#include <algorithm>
#include <cctype>
#include <deque>
#include <iterator>
#include <limits>

namespace {

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool containsIgnoreCase(const std::string& haystack, const std::string& lowerNeedle) {
    auto it = std::search(haystack.begin(), haystack.end(), lowerNeedle.begin(), lowerNeedle.end(),
                          [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
    return it != haystack.end();
}

struct Prepared {
    std::vector<std::string> words;        // tokenized, lower-case keywords
    std::string grepLower;
    std::uint32_t moduleId = 0;
    bool impossible = false;               // e.g. unknown module -> nothing can match
};

Prepared prepare(const LogDatabase& db, const FilterCriteria& f) {
    Prepared p;
    for (const auto& k : f.keywords)
        for (auto& t : tokenize(k)) p.words.push_back(std::move(t));
    if (f.grep) p.grepLower = toLower(*f.grep);
    if (f.module && !db.findModule(*f.module, p.moduleId)) p.impossible = true;
    return p;
}

bool hasAllWords(const std::string& message, const std::vector<std::string>& words) {
    if (words.empty()) return true;
    std::vector<std::string> toks = tokenize(message);
    for (const auto& w : words)
        if (std::find(toks.begin(), toks.end(), w) == toks.end()) return false;
    return true;
}

bool matchesLinear(const LogEntry& e, const FilterCriteria& f, const Prepared& p) {
    if (f.level && e.level != *f.level) return false;
    if (f.minLevel && e.level < *f.minLevel) return false;
    if (f.module && e.moduleId != p.moduleId) return false;
    if (f.fromMs && e.timestampMs < *f.fromMs) return false;
    if (f.toMs && e.timestampMs > *f.toMs) return false;
    if (!hasAllWords(e.message, p.words)) return false;
    if (f.grep && !containsIgnoreCase(e.message, p.grepLower)) return false;
    return true;
}

}  // namespace

std::vector<std::size_t> applyFilter(const LogDatabase& db, const FilterCriteria& f, bool useIndex) {
    std::vector<std::size_t> result;
    Prepared p = prepare(db, f);
    if (p.impossible) return result;

    const auto& entries = db.entries();

    // ---------- baseline: linear scan, O(n * work per entry) ----------
    if (!useIndex) {
        for (const LogEntry& e : entries)
            if (matchesLinear(e, f, p)) result.push_back(e.id);
        return result;
    }

    // ---------- indexed: binary search + posting-list intersection ----------
    const std::int64_t from = f.fromMs.value_or(std::numeric_limits<std::int64_t>::min());
    const std::int64_t to = f.toMs.value_or(std::numeric_limits<std::int64_t>::max());
    auto range = db.timeRange(from, to);                    // O(log n)
    if (range.first >= range.second) return result;

    std::vector<const std::vector<std::size_t>*> lists;
    std::deque<std::vector<std::size_t>> owned;             // deque: stable addresses

    if (f.level) lists.push_back(&db.byLevel(*f.level));
    if (f.minLevel) {
        owned.emplace_back();
        for (std::size_t l = static_cast<std::size_t>(*f.minLevel);
             l < static_cast<std::size_t>(Level::Unknown); ++l) {
            const auto& v = db.byLevel(static_cast<Level>(l));
            owned.back().insert(owned.back().end(), v.begin(), v.end());
        }
        std::sort(owned.back().begin(), owned.back().end());
        lists.push_back(&owned.back());
    }
    if (f.module) lists.push_back(&db.byModule(p.moduleId));
    for (const auto& w : p.words) {
        const auto* posting = db.byKeyword(w);
        if (!posting) return result;                         // word never appears
        lists.push_back(posting);
    }

    std::vector<std::size_t> candidates;
    if (lists.empty()) {
        candidates.resize(range.second - range.first);
        for (std::size_t i = 0; i < candidates.size(); ++i) candidates[i] = range.first + i;
    } else {
        // start with the smallest list, then intersect the rest
        std::sort(lists.begin(), lists.end(),
                  [](const auto* a, const auto* b) { return a->size() < b->size(); });
        auto b = std::lower_bound(lists[0]->begin(), lists[0]->end(), range.first);
        auto e = std::lower_bound(b, lists[0]->end(), range.second);
        candidates.assign(b, e);
        std::vector<std::size_t> tmp;
        for (std::size_t i = 1; i < lists.size() && !candidates.empty(); ++i) {
            tmp.clear();
            std::set_intersection(candidates.begin(), candidates.end(),
                                  lists[i]->begin(), lists[i]->end(), std::back_inserter(tmp));
            candidates.swap(tmp);
        }
    }

    // substring search cannot use the word index -> verify on the remaining candidates only
    if (f.grep) {
        for (std::size_t id : candidates)
            if (containsIgnoreCase(entries[id].message, p.grepLower)) result.push_back(id);
        return result;
    }
    return candidates;
}
