#!/usr/bin/env bash
# Rebuilds the Linux binary that the Vercel function runs.
# Must be run on Linux x86_64 (use WSL on Windows, or a GitHub Codespace).
set -e
g++ -std=c++17 -O2 -static -Iinclude src/*.cpp -o vendor/loganalyzer
strip vendor/loganalyzer
chmod +x vendor/loganalyzer
echo "Built vendor/loganalyzer"
