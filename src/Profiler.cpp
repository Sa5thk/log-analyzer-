#include "Profiler.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>

#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #include <psapi.h>
#elif !defined(__linux__)
  #include <sys/resource.h>
#endif

#if defined(__linux__)
static std::size_t readProcStatusBytes(const char* key) {
    std::ifstream f("/proc/self/status");
    std::string line;
    const std::size_t keyLen = std::strlen(key);
    while (std::getline(f, line))
        if (line.compare(0, keyLen, key) == 0)
            return static_cast<std::size_t>(std::strtoull(line.c_str() + keyLen, nullptr, 10)) * 1024;
    return 0;
}
#endif

std::size_t currentRssBytes() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return pmc.WorkingSetSize;
    return 0;
#elif defined(__linux__)
    return readProcStatusBytes("VmRSS:");
#else
    return peakRssBytes();            // macOS/BSD: current RSS needs Mach APIs, use the peak instead
#endif
}

std::size_t peakRssBytes() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return pmc.PeakWorkingSetSize;
    return 0;
#elif defined(__linux__)
    return readProcStatusBytes("VmHWM:");
#else
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) == 0) return static_cast<std::size_t>(ru.ru_maxrss);   // bytes on macOS
    return 0;
#endif
}

void Profiler::record(const std::string& name, double ms) {
    phases_.push_back({name, ms, currentRssBytes()});
}

void Profiler::report(std::ostream& os, std::size_t dbBytes) const {
    const double MB = 1024.0 * 1024.0;
    os << "\n=== Profile ===\n";
    os << std::left << std::setw(28) << "phase" << std::right << std::setw(12) << "time (ms)"
       << std::setw(14) << "RSS (MB)" << "\n";
    double total = 0;
    for (const auto& p : phases_) {
        os << std::left << std::setw(28) << p.name << std::right << std::setw(12) << std::fixed
           << std::setprecision(3) << p.ms << std::setw(14) << std::setprecision(1) << p.rssBytes / MB << "\n";
        total += p.ms;
    }
    os << std::left << std::setw(28) << "total" << std::right << std::setw(12) << std::setprecision(3) << total << "\n";
    os << "peak RSS            : " << std::setprecision(1) << peakRssBytes() / MB << " MB\n";
    if (dbBytes) os << "database (estimated): " << std::setprecision(1) << dbBytes / MB << " MB\n";
}
