// Minimal self-contained test runner (no external framework needed).
#include "Analyzer.h"
#include "Filter.h"
#include "LogDatabase.h"
#include "LogParser.h"

#include <cstdlib>
#include <iostream>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; \
    std::cerr << "FAILED " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; } } while (0)

static void testTimestamps() {
    std::int64_t ms;
    CHECK(parseTimestamp("2026-12-11 10:15:32.123", ms));
    CHECK(formatTimestamp(ms) == "2026-12-11 10:15:32.123");
    CHECK(toEpochMillis(1970, 1, 1, 0, 0, 0, 0) == 0);
    CHECK(toEpochMillis(2000, 3, 1, 0, 0, 0, 0) - toEpochMillis(2000, 2, 28, 0, 0, 0, 0) == 2 * 86400000LL);  // leap year
    CHECK(!parseTimestamp("2026-13-01", ms));
}

static void testParser() {
    std::int64_t ts; Level lvl; std::string mod, msg;
    CHECK(parseLogLine("2026-12-11 10:00:00.5 [warning] [db] slow query", ts, lvl, mod, msg));
    CHECK(lvl == Level::Warn && mod == "db" && msg == "slow query");
    CHECK(parseLogLine("2026-12-11 10:00:00 [INFO] no module here", ts, lvl, mod, msg));
    CHECK(mod == "general");
    CHECK(!parseLogLine("not a log line at all, really not", ts, lvl, mod, msg));
    CHECK(!parseLogLine("2026-12-11 10:00:00 [NOPE] [x] y", ts, lvl, mod, msg));
}

static LogDatabase buildDb() {
    LogDatabase db;
    std::int64_t t0 = toEpochMillis(2026, 12, 11, 10, 0, 0, 0);
    // deliberately out of order: the database must sort them
    db.addEntry(1, t0 + 5000, Level::Error, "db", "Connection timeout after 5000 ms");
    db.addEntry(2, t0 + 1000, Level::Info, "api", "Server started");
    db.addEntry(3, t0 + 3000, Level::Warn, "db", "Slow query 1200 ms");
    db.addEntry(4, t0 + 4000, Level::Error, "api", "Unhandled exception");
    db.addEntry(5, t0 + 6000, Level::Error, "db", "Connection timeout after 5100 ms");
    db.buildIndexes();
    return db;
}

static void testDatabaseAndFilter() {
    LogDatabase db = buildDb();
    CHECK(db.size() == 5);
    CHECK(db.entries().front().message == "Server started");           // sorted by time
    CHECK(db.entries()[2].id == 2);

    FilterCriteria f;
    f.level = Level::Error;
    CHECK(applyFilter(db, f, true).size() == 3);

    f = {};
    f.minLevel = Level::Warn; f.module = "db";
    CHECK(applyFilter(db, f, true).size() == 3);

    f = {};
    f.keywords = {"timeout"};
    CHECK(applyFilter(db, f, true).size() == 2);

    f = {};
    f.grep = "SLOW";
    CHECK(applyFilter(db, f, true).size() == 1);

    f = {};
    f.module = "nope";
    CHECK(applyFilter(db, f, true).empty());

    // indexed path and linear path must always agree
    FilterCriteria combos[4];
    combos[0].minLevel = Level::Info;
    combos[1].level = Level::Error; combos[1].fromMs = toEpochMillis(2026, 12, 11, 10, 0, 4, 0);
    combos[2].keywords = {"connection", "timeout"}; combos[2].module = "db";
    combos[3].toMs = toEpochMillis(2026, 12, 11, 10, 0, 3, 0);
    for (const auto& c : combos) CHECK(applyFilter(db, c, true) == applyFilter(db, c, false));
}

static void testAnalyzer() {
    LogDatabase db = buildDb();
    FilterCriteria f; f.level = Level::Error;
    auto ids = applyFilter(db, f, true);

    auto top = topMessages(db, ids, 5);
    CHECK(!top.empty() && top[0].count == 2);
    CHECK(top[0].pattern == "Connection timeout after # ms");
    CHECK(normalizeMessage("a 12 b 345\nsecond line 9") == "a # b #");

    CHECK(detectBursts(db, ids, 3000, 2).size() == 1);                // errors at +4s,+5s,+6s
    CHECK(detectBursts(db, ids, 500, 2).empty());

    std::vector<std::size_t> v = ids;
    sortIds(db, v, SortKey::Length, true, 0);
    CHECK(db.entries()[v[0]].message.size() >= db.entries()[v[1]].message.size());

    auto h = histogram(db, ids, 60000);
    CHECK(h.size() == 1 && h[0].second == 3);
}

int main() {
    testTimestamps();
    testParser();
    testDatabaseAndFilter();
    testAnalyzer();
    if (failures == 0) std::cout << "All tests passed.\n";
    else std::cout << failures << " check(s) FAILED.\n";
    return failures == 0 ? 0 : 1;
}
