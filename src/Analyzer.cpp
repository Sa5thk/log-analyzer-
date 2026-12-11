#include "Analyzer.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <unordered_map>

SummaryStats summarize(const LogDatabase& db, const std::vector<std::size_t>& ids) {
    SummaryStats s;
    s.total = ids.size();
    std::vector<std::size_t> moduleCounts(db.modules().size(), 0);
    bool first = true;
    for (std::size_t id : ids) {
        const LogEntry& e = db.entries()[id];
        ++s.perLevel[static_cast<std::size_t>(e.level)];
        ++moduleCounts[e.moduleId];
        if (first) { s.firstMs = s.lastMs = e.timestampMs; first = false; }
        else {
            s.firstMs = std::min(s.firstMs, e.timestampMs);
            s.lastMs = std::max(s.lastMs, e.timestampMs);
        }
    }
    for (std::size_t m = 0; m < moduleCounts.size(); ++m)
        if (moduleCounts[m] > 0) s.perModule.emplace_back(db.moduleName(static_cast<std::uint32_t>(m)), moduleCounts[m]);
    std::sort(s.perModule.begin(), s.perModule.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    return s;
}

std::string normalizeMessage(const std::string& message) {
    std::string out;
    std::size_t end = message.find('\n');                    // only the first line identifies the error
    if (end == std::string::npos) end = message.size();
    out.reserve(end);
    bool inDigits = false;
    for (std::size_t i = 0; i < end; ++i) {
        if (std::isdigit(static_cast<unsigned char>(message[i]))) {
            if (!inDigits) out.push_back('#');
            inDigits = true;
        } else {
            out.push_back(message[i]);
            inDigits = false;
        }
    }
    return out;
}

std::vector<TopMessage> topMessages(const LogDatabase& db, const std::vector<std::size_t>& ids, std::size_t n) {
    std::unordered_map<std::string, TopMessage> groups;      // hash table: pattern -> aggregate
    groups.reserve(1024);
    for (std::size_t id : ids) {
        std::string key = normalizeMessage(db.entries()[id].message);
        auto it = groups.find(key);
        if (it == groups.end()) {
            TopMessage t;
            t.pattern = key;
            t.count = 1;
            t.firstId = t.lastId = id;
            groups.emplace(std::move(key), std::move(t));
        } else {
            ++it->second.count;
            it->second.firstId = std::min(it->second.firstId, id);
            it->second.lastId = std::max(it->second.lastId, id);
        }
    }
    std::vector<TopMessage> v;
    v.reserve(groups.size());
    for (auto& kv : groups) v.push_back(std::move(kv.second));
    n = std::min(n, v.size());
    std::partial_sort(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n), v.end(),
                      [](const TopMessage& a, const TopMessage& b) {
                          return a.count != b.count ? a.count > b.count : a.pattern < b.pattern;
                      });
    v.resize(n);
    return v;
}

std::vector<std::pair<std::int64_t, std::size_t>> histogram(const LogDatabase& db,
                                                            const std::vector<std::size_t>& ids,
                                                            std::int64_t bucketMs) {
    std::map<std::int64_t, std::size_t> buckets;             // ordered map keeps buckets sorted
    for (std::size_t id : ids) {
        std::int64_t t = db.entries()[id].timestampMs;
        ++buckets[t - (t % bucketMs)];
    }
    return {buckets.begin(), buckets.end()};
}

std::vector<Burst> detectBursts(const LogDatabase& db, const std::vector<std::size_t>& ids,
                                std::int64_t windowMs, std::size_t threshold) {
    std::vector<Burst> bursts;
    if (ids.empty() || threshold == 0) return bursts;
    auto ts = [&](std::size_t i) { return db.entries()[ids[i]].timestampMs; };

    std::size_t left = 0, burstStart = 0, lastEnd = 0;
    for (std::size_t right = 0; right < ids.size(); ++right) {
        while (ts(right) - ts(left) > windowMs) ++left;
        if (right - left + 1 < threshold) continue;
        if (!bursts.empty() && left <= lastEnd) {            // overlaps previous burst -> extend it
            bursts.back().endMs = ts(right);
            bursts.back().count = right - burstStart + 1;
        } else {
            burstStart = left;
            bursts.push_back({ts(left), ts(right), right - left + 1});
        }
        lastEnd = right;
    }
    return bursts;
}

void sortIds(const LogDatabase& db, std::vector<std::size_t>& ids, SortKey key, bool desc, std::size_t limit) {
    if (key == SortKey::Time && !desc) return;               // ids are already chronological
    const auto& E = db.entries();
    auto cmp = [&](std::size_t a, std::size_t b) {
        const LogEntry& x = E[a];
        const LogEntry& y = E[b];
        int c = 0;
        switch (key) {
            case SortKey::Time:   c = (x.timestampMs > y.timestampMs) - (x.timestampMs < y.timestampMs); break;
            case SortKey::Level:  c = static_cast<int>(x.level) - static_cast<int>(y.level); break;
            case SortKey::Module: c = db.moduleName(x.moduleId).compare(db.moduleName(y.moduleId)); break;
            case SortKey::Length: c = (x.message.size() > y.message.size()) - (x.message.size() < y.message.size()); break;
        }
        if (c == 0) return a < b;                             // deterministic tie-break
        return desc ? c > 0 : c < 0;
    };
    if (limit > 0 && limit < ids.size())
        std::partial_sort(ids.begin(), ids.begin() + static_cast<std::ptrdiff_t>(limit), ids.end(), cmp);
    else
        std::sort(ids.begin(), ids.end(), cmp);
}
