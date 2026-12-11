// log_generator.cpp - creates realistic synthetic log files for testing and benchmarking.
// Usage: loggen <output-file> <number-of-lines> [seed]
#include "LogEntry.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

struct ModuleTemplates {
    const char* name;
    std::vector<const char*> info, warn, error;
};

const std::vector<ModuleTemplates>& modules() {
    static const std::vector<ModuleTemplates> m = {
        {"auth",
         {"User %d logged in from session %d", "Token refreshed for user %d", "Logout for user %d"},
         {"Slow password hash for user %d took %d ms", "Too many login attempts for user %d"},
         {"Invalid token for user %d", "Login failed for user %d: bad credentials"}},
        {"db",
         {"Query executed in %d ms (pool %d)", "Connection pool resized to %d", "Transaction %d committed"},
         {"Slow query detected: %d ms on pool %d", "Pool %d almost exhausted (%d active)"},
         {"Connection timeout after %d ms on pool %d", "Deadlock detected in transaction %d", "Failed to acquire lock %d"}},
        {"api",
         {"GET /orders/%d returned 200 in %d ms", "POST /cart/%d returned 201", "Request %d completed"},
         {"Rate limit reached for client %d", "Response %d ms exceeds SLA of 500 ms"},
         {"Unhandled exception in handler %d", "Upstream returned 502 for request %d"}},
        {"cache",
         {"Cache hit for key %d", "Cache miss for key %d", "Evicted %d entries"},
         {"Cache memory at %d percent", "Eviction storm: %d keys removed"},
         {"Cache node %d unreachable", "Serialization failure for key %d"}},
        {"scheduler",
         {"Job %d started", "Job %d finished in %d ms", "Next run scheduled in %d s"},
         {"Job %d is running late by %d ms", "Queue length %d above soft limit"},
         {"Job %d failed with exit code %d", "Worker %d crashed"}},
        {"network",
         {"Heartbeat from node %d", "Connected to peer %d", "Bytes sent: %d"},
         {"Packet loss %d percent on link %d", "Retrying connection to peer %d (attempt %d)"},
         {"Connection reset by peer %d", "DNS lookup failed for host %d"}},
        {"payment",
         {"Payment %d authorised", "Refund %d processed", "Invoice %d generated"},
         {"Payment provider latency %d ms", "Retrying payment %d (attempt %d)"},
         {"Payment %d declined: code %d", "Gateway timeout for payment %d"}},
    };
    return m;
}

const char* kStackTrace[] = {
    "    at Service::process(Service.cpp:142)",
    "    at Handler::run(Handler.cpp:77)",
    "    at ThreadPool::worker(ThreadPool.cpp:31)",
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: loggen <output-file> <number-of-lines> [seed]\n";
        return 1;
    }
    const std::size_t lines = std::strtoull(argv[2], nullptr, 10);
    const unsigned seed = argc > 3 ? static_cast<unsigned>(std::strtoul(argv[3], nullptr, 10)) : 42u;

    std::ofstream out(argv[1], std::ios::binary);
    if (!out) { std::cerr << "cannot open " << argv[1] << "\n"; return 1; }

    std::mt19937 rng(seed);
    std::discrete_distribution<int> levelDist({5, 25, 50, 12, 7, 1});     // TRACE..FATAL
    std::uniform_int_distribution<int> num(1, 5000), gap(0, 60), pickModule(0, static_cast<int>(modules().size()) - 1);
    std::uniform_real_distribution<double> coin(0.0, 1.0);

    std::int64_t now = toEpochMillis(2026, 12, 11, 8, 0, 0, 0);
    int burstLeft = 0;
    char msg[256];

    for (std::size_t i = 0; i < lines; ++i) {
        int level;
        const ModuleTemplates* mod;
        if (burstLeft > 0) {                    // simulated incident: many DB errors in a short time
            --burstLeft;
            level = 4;
            mod = &modules()[1];
            now += 20;
        } else {
            if (coin(rng) < 0.00001) burstLeft = 40;
            level = levelDist(rng);
            mod = &modules()[pickModule(rng)];
            now += gap(rng);
        }

        const std::vector<const char*>* pool = &mod->info;
        if (level == 3) pool = &mod->warn;
        else if (level >= 4) pool = &mod->error;
        const char* tmpl = (*pool)[rng() % pool->size()];
        if (level <= 1) std::snprintf(msg, sizeof msg, "Debug detail %d for request %d", num(rng), num(rng));
        else std::snprintf(msg, sizeof msg, tmpl, num(rng), num(rng));

        out << formatTimestamp(now) << " [" << levelToString(static_cast<Level>(level)) << "] ["
            << mod->name << "] " << msg << '\n';
        if (level == 5 || (level == 4 && coin(rng) < 0.05))      // some errors carry a stack trace
            for (const char* frame : kStackTrace) out << frame << '\n';
    }
    std::cerr << "wrote " << lines << " log entries to " << argv[1] << "\n";
    return 0;
}
