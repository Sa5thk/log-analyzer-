#include "Cli.h"

#include "Analyzer.h"
#include "Filter.h"
#include "LogDatabase.h"
#include "LogParser.h"
#include "Profiler.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

// ------------------------------------------------------------------ options
struct Options {
    std::string file;
    FilterCriteria filter;
    std::size_t limit = 50;              // 0 = unlimited
    SortKey sortKey = SortKey::Time;
    bool desc = false;
    std::size_t context = 0;
    std::size_t top = 0;
    std::string histogram;               // second | minute | hour | day
    bool bursts = false;
    std::int64_t burstWindowMs = 0;
    std::size_t burstThreshold = 0;
    bool count = false, stats = false, show = false, color = false;
    bool profile = false, noIndex = false, benchmark = false, interactive = false, help = false;
};

const char* kUsage = R"(Log Analyzer & Debugging System

USAGE
  loganalyzer <logfile> [options]
  loganalyzer <logfile> -i                 interactive shell

FILTERS (all combined with AND)
  -l, --level LEVEL        only this level (TRACE DEBUG INFO WARN ERROR FATAL)
      --min-level LEVEL    this level or more severe
  -m, --module NAME        only this module
  -k, --keyword WORD       message must contain the word (repeatable)
  -g, --grep TEXT          case-insensitive substring search in the message
      --from TIME          "YYYY-MM-DD" or "YYYY-MM-DD HH:MM:SS[.mmm]" (inclusive)
      --to TIME            same format (a bare date means the end of that day)

OUTPUT
  -n, --limit N            max entries to print (default 50, 0 = all)
      --sort KEY           time | level | module | length
      --desc               descending order
  -C, --context N          show N surrounding entries around every match (like grep -C)
      --count              only print the number of matches
      --show               print entries even when an analysis option is used
      --color              colorize levels

ANALYSIS (applied to the filtered entries)
      --stats              level / module breakdown
      --top N              N most frequent message patterns (digits normalised to #)
      --histogram UNIT     second | minute | hour | day
      --bursts SEC:COUNT   find >= COUNT entries inside any SEC-second window

PERFORMANCE
      --profile            time + memory for each phase
      --no-index           force linear scan (compare with the indexed path)
      --benchmark          run the filter 5x with and without indexes

  -i, --interactive        start the interactive shell
  -h, --help               show this help

EXAMPLES
  loganalyzer app.log --level ERROR --module db --limit 20
  loganalyzer app.log --min-level WARN --keyword timeout --from 2026-12-11 --to "2026-12-11 10:30:00"
  loganalyzer app.log --level ERROR --top 5
  loganalyzer app.log --level ERROR --histogram minute
  loganalyzer app.log --level ERROR --bursts 5:10
  loganalyzer app.log --grep "deadlock" -C 3 --color
  loganalyzer app.log --sort length --desc -n 10
)";

std::size_t toSize(const std::string& text, const std::string& flag) {
    try {
        std::size_t pos = 0;
        unsigned long long v = std::stoull(text, &pos);
        if (pos != text.size()) throw std::invalid_argument("trailing");
        return static_cast<std::size_t>(v);
    } catch (const std::exception&) {
        throw std::runtime_error("invalid number for " + flag + ": " + text);
    }
}

Level toLevel(const std::string& text) {
    Level l = levelFromString(text);
    if (l == Level::Unknown) throw std::runtime_error("unknown level: " + text);
    return l;
}

std::int64_t toTime(const std::string& text, bool isEnd) {
    std::int64_t ms;
    if (!parseTimestamp(text, ms)) throw std::runtime_error("invalid time: " + text);
    if (isEnd && text.size() == 10) ms += 86399999;          // bare date -> end of that day
    return ms;
}

Options parseArguments(const std::vector<std::string>& args) {
    Options o;
    auto next = [&](std::size_t& i, const std::string& flag) -> const std::string& {
        if (i + 1 >= args.size()) throw std::runtime_error("missing value for " + flag);
        return args[++i];
    };
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "-h" || a == "--help") o.help = true;
        else if (a == "-l" || a == "--level") o.filter.level = toLevel(next(i, a));
        else if (a == "--min-level") o.filter.minLevel = toLevel(next(i, a));
        else if (a == "-m" || a == "--module") o.filter.module = next(i, a);
        else if (a == "-k" || a == "--keyword") o.filter.keywords.push_back(next(i, a));
        else if (a == "-g" || a == "--grep") o.filter.grep = next(i, a);
        else if (a == "--from") o.filter.fromMs = toTime(next(i, a), false);
        else if (a == "--to") o.filter.toMs = toTime(next(i, a), true);
        else if (a == "-n" || a == "--limit") o.limit = toSize(next(i, a), a);
        else if (a == "--sort") {
            const std::string& k = next(i, a);
            if (k == "time") o.sortKey = SortKey::Time;
            else if (k == "level") o.sortKey = SortKey::Level;
            else if (k == "module") o.sortKey = SortKey::Module;
            else if (k == "length") o.sortKey = SortKey::Length;
            else throw std::runtime_error("unknown sort key: " + k);
        }
        else if (a == "--desc") o.desc = true;
        else if (a == "-C" || a == "--context") o.context = toSize(next(i, a), a);
        else if (a == "--count") o.count = true;
        else if (a == "--stats") o.stats = true;
        else if (a == "--show") o.show = true;
        else if (a == "--color") o.color = true;
        else if (a == "--top") o.top = toSize(next(i, a), a);
        else if (a == "--histogram") {
            o.histogram = next(i, a);
            if (o.histogram != "second" && o.histogram != "minute" &&
                o.histogram != "hour" && o.histogram != "day")
                throw std::runtime_error("histogram unit must be second|minute|hour|day");
        }
        else if (a == "--bursts") {
            const std::string& v = next(i, a);
            std::size_t colon = v.find(':');
            if (colon == std::string::npos) throw std::runtime_error("--bursts expects SEC:COUNT");
            o.burstWindowMs = static_cast<std::int64_t>(toSize(v.substr(0, colon), a)) * 1000;
            o.burstThreshold = toSize(v.substr(colon + 1), a);
            o.bursts = true;
        }
        else if (a == "--profile") o.profile = true;
        else if (a == "--no-index") o.noIndex = true;
        else if (a == "--benchmark") o.benchmark = true;
        else if (a == "-i" || a == "--interactive") o.interactive = true;
        else if (!a.empty() && a[0] == '-') throw std::runtime_error("unknown option: " + a);
        else if (o.file.empty()) o.file = a;
        else throw std::runtime_error("unexpected argument: " + a);
    }
    return o;
}

std::vector<std::string> splitArgs(const std::string& line) {      // supports "quoted words"
    std::vector<std::string> out;
    std::string cur;
    bool inQuote = false, hasToken = false;
    char quote = 0;
    for (char c : line) {
        if (inQuote) {
            if (c == quote) inQuote = false; else cur.push_back(c);
        } else if (c == '"' || c == '\'') {
            inQuote = true; quote = c; hasToken = true;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            if (hasToken || !cur.empty()) { out.push_back(cur); cur.clear(); hasToken = false; }
        } else {
            cur.push_back(c);
        }
    }
    if (hasToken || !cur.empty()) out.push_back(cur);
    return out;
}

// ------------------------------------------------------------------ printing
const char* kReset = "\033[0m";

const char* levelColor(Level l) {
    switch (l) {
        case Level::Trace: return "\033[90m";
        case Level::Debug: return "\033[36m";
        case Level::Info:  return "\033[32m";
        case Level::Warn:  return "\033[33m";
        case Level::Error: return "\033[31m";
        case Level::Fatal: return "\033[1;41;97m";
        default:           return "";
    }
}

void printEntry(const LogDatabase& db, const LogEntry& e, bool color, const char* marker = "") {
    std::cout << marker << std::setw(7) << e.lineNo << " | " << formatTimestamp(e.timestampMs) << " [";
    if (color) std::cout << levelColor(e.level);
    std::cout << levelToString(e.level);
    if (color) std::cout << kReset;
    std::cout << "] [" << db.moduleName(e.moduleId) << "] " << e.message << "\n";
}

void printEntries(const LogDatabase& db, const std::vector<std::size_t>& ids, bool color) {
    for (std::size_t id : ids) printEntry(db, db.entries()[id], color);
}

void printWithContext(const LogDatabase& db, std::vector<std::size_t> ids, std::size_t ctx, bool color) {
    if (ids.empty()) return;
    std::sort(ids.begin(), ids.end());
    const std::size_t last = db.size() - 1;
    std::vector<std::pair<std::size_t, std::size_t>> ranges;             // merged [lo, hi] windows
    for (std::size_t id : ids) {
        std::size_t lo = id > ctx ? id - ctx : 0;
        std::size_t hi = std::min(id + ctx, last);
        if (!ranges.empty() && lo <= ranges.back().second + 1) ranges.back().second = std::max(ranges.back().second, hi);
        else ranges.emplace_back(lo, hi);
    }
    std::unordered_set<std::size_t> matches(ids.begin(), ids.end());
    for (std::size_t r = 0; r < ranges.size(); ++r) {
        if (r > 0) std::cout << "   --\n";
        for (std::size_t i = ranges[r].first; i <= ranges[r].second; ++i)
            printEntry(db, db.entries()[i], color, matches.count(i) ? "> " : "  ");
    }
}

std::string bar(std::size_t value, std::size_t maxValue, std::size_t width = 40) {
    if (maxValue == 0) return "";
    std::size_t n = value * width / maxValue;
    if (value > 0 && n == 0) n = 1;
    return std::string(n, '#');
}

std::string formatDuration(std::int64_t ms) {
    std::int64_t s = ms / 1000;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%lldh %02lldm %02llds", static_cast<long long>(s / 3600),
                  static_cast<long long>((s / 60) % 60), static_cast<long long>(s % 60));
    return buf;
}

void printStats(const LogDatabase& db, const std::vector<std::size_t>& ids) {
    SummaryStats s = summarize(db, ids);
    std::cout << "\n=== Summary ===\n";
    std::cout << "entries   : " << s.total << "\n";
    if (s.total == 0) return;
    std::cout << "time span : " << formatTimestamp(s.firstMs) << "  ->  " << formatTimestamp(s.lastMs)
              << "  (" << formatDuration(s.lastMs - s.firstMs) << ")\n";
    std::size_t maxLevel = *std::max_element(s.perLevel.begin(), s.perLevel.end());
    std::cout << "\nby level\n";
    for (std::size_t l = 0; l < static_cast<std::size_t>(Level::Unknown); ++l) {
        double pct = 100.0 * static_cast<double>(s.perLevel[l]) / static_cast<double>(s.total);
        std::cout << "  " << std::left << std::setw(6) << levelToString(static_cast<Level>(l)) << std::right
                  << std::setw(10) << s.perLevel[l] << std::setw(7) << std::fixed << std::setprecision(1) << pct
                  << "%  " << bar(s.perLevel[l], maxLevel) << "\n";
    }
    std::cout << "\nby module\n";
    std::size_t maxModule = s.perModule.empty() ? 0 : s.perModule.front().second;
    for (const auto& m : s.perModule)
        std::cout << "  " << std::left << std::setw(14) << m.first << std::right << std::setw(10) << m.second
                  << "  " << bar(m.second, maxModule) << "\n";
}

void printTop(const LogDatabase& db, const std::vector<std::size_t>& ids, std::size_t n) {
    std::cout << "\n=== Top " << n << " message patterns ===\n";
    int rank = 1;
    for (const auto& t : topMessages(db, ids, n)) {
        std::cout << std::setw(3) << rank++ << ". " << std::setw(8) << t.count << "x  " << t.pattern << "\n"
                  << "              first: line " << db.entries()[t.firstId].lineNo
                  << "   last: line " << db.entries()[t.lastId].lineNo << "\n";
    }
}

void printHistogram(const LogDatabase& db, const std::vector<std::size_t>& ids, const std::string& unit) {
    std::int64_t bucket = unit == "second" ? 1000 : unit == "minute" ? 60000 : unit == "hour" ? 3600000 : 86400000;
    auto h = histogram(db, ids, bucket);
    std::size_t maxCount = 0;
    for (const auto& b : h) maxCount = std::max(maxCount, b.second);
    std::cout << "\n=== Histogram (per " << unit << ") ===\n";
    for (const auto& b : h)
        std::cout << formatTimestamp(b.first).substr(0, unit == "day" ? 10 : unit == "hour" ? 13 : unit == "minute" ? 16 : 19)
                  << "  " << std::setw(8) << b.second << "  " << bar(b.second, maxCount) << "\n";
}

void printBursts(const LogDatabase& db, const std::vector<std::size_t>& ids, const Options& o) {
    auto bursts = detectBursts(db, ids, o.burstWindowMs, o.burstThreshold);
    std::cout << "\n=== Bursts (>= " << o.burstThreshold << " entries within " << o.burstWindowMs / 1000 << "s) ===\n";
    if (bursts.empty()) { std::cout << "none found\n"; return; }
    for (const auto& b : bursts)
        std::cout << formatTimestamp(b.startMs) << "  ->  " << formatTimestamp(b.endMs)
                  << "   " << b.count << " entries\n";
}

// ------------------------------------------------------------------ execution
void runBenchmark(const LogDatabase& db, const Options& o) {
    const int rounds = 5;
    double avg[2] = {0, 0};
    std::size_t matches[2] = {0, 0};
    for (int mode = 0; mode < 2; ++mode) {                    // 0 = indexed, 1 = linear
        Timer t;
        for (int r = 0; r < rounds; ++r) matches[mode] = applyFilter(db, o.filter, mode == 0).size();
        avg[mode] = t.elapsedMs() / rounds;
    }
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "\n=== Benchmark (" << rounds << " rounds, " << db.size() << " entries) ===\n";
    std::cout << "indexed : " << avg[0] << " ms/query  (" << matches[0] << " matches)\n";
    std::cout << "linear  : " << avg[1] << " ms/query  (" << matches[1] << " matches)\n";
    if (avg[0] > 0) std::cout << "speed-up: " << avg[1] / avg[0] << "x\n";
    if (matches[0] != matches[1]) std::cout << "WARNING: indexed and linear results differ!\n";
}

void execute(const LogDatabase& db, const Options& o, Profiler& prof) {
    std::vector<std::size_t> ids;
    {
        Profiler::Scope s(prof, o.noIndex ? "filter (linear scan)" : "filter (indexed)");
        ids = applyFilter(db, o.filter, !o.noIndex);
    }
    if (o.count) { std::cout << ids.size() << "\n"; return; }
    std::cerr << "Matched " << ids.size() << " of " << db.size() << " entries\n";

    const bool analysis = o.stats || o.top > 0 || !o.histogram.empty() || o.bursts;
    {
        Profiler::Scope s(prof, "analysis");
        if (o.stats) printStats(db, ids);
        if (o.top > 0) printTop(db, ids, o.top);
        if (!o.histogram.empty()) printHistogram(db, ids, o.histogram);
        if (o.bursts) printBursts(db, ids, o);
    }
    if (analysis && !o.show) return;

    Profiler::Scope s(prof, "sort + print");
    std::vector<std::size_t> shown = ids;
    sortIds(db, shown, o.sortKey, o.desc, o.limit);
    if (o.limit > 0 && shown.size() > o.limit) shown.resize(o.limit);
    if (o.context > 0) printWithContext(db, shown, o.context, o.color);
    else printEntries(db, shown, o.color);
    if (o.limit > 0 && ids.size() > o.limit)
        std::cerr << "... " << ids.size() - o.limit << " more (use --limit 0 to show all)\n";
}

const char* kShellHelp = R"(Shell commands:
  help               this text
  info               overall summary of the loaded file
  modules            list modules
  quit | exit        leave
Anything else is parsed like command-line options, e.g.
  --level ERROR --module db --limit 10
  --min-level WARN --keyword timeout --top 5
  --grep "connection reset" -C 2 --color
)";

void runShell(const LogDatabase& db, const Options& session) {
    std::cout << "Interactive mode. Type 'help' for commands, 'quit' to exit.\n";
    std::string line;
    while (std::cout << "log> " << std::flush, std::getline(std::cin, line)) {
        std::vector<std::string> tokens = splitArgs(line);
        if (tokens.empty()) continue;
        const std::string& cmd = tokens[0];
        if (cmd == "quit" || cmd == "exit" || cmd == "q") break;
        if (cmd == "help") { std::cout << kShellHelp; continue; }
        if (cmd == "info") {
            std::vector<std::size_t> all(db.size());
            std::iota(all.begin(), all.end(), std::size_t{0});
            printStats(db, all);
            continue;
        }
        if (cmd == "modules") {
            for (const auto& m : db.modules()) std::cout << "  " << m << "\n";
            continue;
        }
        try {
            Options o = parseArguments(tokens);
            o.color = o.color || session.color;
            o.noIndex = o.noIndex || session.noIndex;
            if (o.benchmark) { runBenchmark(db, o); continue; }
            Profiler prof;
            execute(db, o, prof);
            if (o.profile) prof.report(std::cerr, db.estimatedBytes());
        } catch (const std::exception& ex) {
            std::cout << "error: " << ex.what() << "\n";
        }
    }
}

}  // namespace

// ------------------------------------------------------------------ entry point
int runCli(int argc, char** argv) {
    try {
        std::vector<std::string> args(argv + 1, argv + argc);
        Options o = parseArguments(args);
        if (args.empty() || o.help) { std::cout << kUsage; return args.empty() ? 1 : 0; }
        if (o.file.empty()) throw std::runtime_error("no log file given (see --help)");

        Profiler prof;
        LogDatabase db;
        ParseStats ps;
        {
            Profiler::Scope s(prof, "read + parse");
            if (!loadLogFile(o.file, db, ps)) throw std::runtime_error("cannot open file: " + o.file);
        }
        {
            Profiler::Scope s(prof, "sort + build indexes");
            db.buildIndexes();
        }
        char sizeText[32];
        std::snprintf(sizeText, sizeof sizeText, "%.2f MB", static_cast<double>(ps.bytesRead) / (1024.0 * 1024.0));
        std::cerr << "Loaded " << ps.parsedEntries << " entries from " << ps.totalLines << " lines ("
                  << ps.continuationLines << " continuation, " << ps.skippedLines << " skipped), "
                  << sizeText << "\n";
        if (db.empty()) throw std::runtime_error("no valid log entries found");

        if (o.interactive) runShell(db, o);
        else if (o.benchmark) runBenchmark(db, o);
        else execute(db, o, prof);

        if (o.profile) prof.report(std::cerr, db.estimatedBytes());
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
