#pragma once
// Profiler.h - execution-time and memory measurement helpers.
#include <chrono>
#include <cstddef>
#include <ostream>
#include <string>
#include <vector>

class Timer {
public:
    Timer() : start_(Clock::now()) {}
    void reset() { start_ = Clock::now(); }
    double elapsedMs() const {
        return std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
    }
private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start_;
};

std::size_t currentRssBytes();   // resident set size right now (0 if unsupported)
std::size_t peakRssBytes();      // highest resident set size so far

class Profiler {
public:
    struct Phase { std::string name; double ms; std::size_t rssBytes; };

    // RAII helper: times the enclosing scope and records it on destruction.
    class Scope {
    public:
        Scope(Profiler& p, std::string name) : profiler_(p), name_(std::move(name)) {}
        ~Scope() { profiler_.record(name_, timer_.elapsedMs()); }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    private:
        Profiler& profiler_;
        std::string name_;
        Timer timer_;
    };

    void record(const std::string& name, double ms);
    void report(std::ostream& os, std::size_t databaseEstimateBytes = 0) const;

private:
    std::vector<Phase> phases_;
};
