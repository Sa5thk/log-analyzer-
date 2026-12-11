# Log Analyzer & Debugging System

A C++17 tool that loads large log files, indexes them, and answers debugging questions in milliseconds:
filter by level / module / keyword / time range, find the most repeated errors, draw time histograms,
detect error bursts, and measure time and memory.

- **Command-line version** (C++): fast, handles millions of lines.
- **Web demo** (Vercel): paste or upload a small log (up to about 4 MB) and run the same C++ engine from the browser.

**Live demo:** `https://log-analyzer-rose.vercel.app`

## Try it on your computer

```bash
make            # build (needs g++ with C++17)
make test       # run unit tests
./bin/loganalyzer sample/sample.log --level ERROR --module db
./bin/loganalyzer sample/sample.log --stats --top 3
./bin/loggen big.log 2000000 && ./bin/loganalyzer big.log --level ERROR --benchmark
```

Run `./bin/loganalyzer --help` for every option.

## How it works

| File | Job |
|---|---|
| `src/LogParser.cpp` | streams the file, parses each line |
| `src/LogDatabase.cpp` | stores entries; builds time, level, module and keyword indexes |
| `src/Filter.cpp` | combines filters using the indexes (or a linear scan for comparison) |
| `src/Analyzer.cpp` | stats, top messages, histogram, burst detection, sorting |
| `src/Profiler.cpp` | time and memory measurement |
| `src/Cli.cpp` | command line and interactive shell |
| `api/analyze.js` | Vercel serverless function that runs the compiled binary |
| `public/index.html` | the web page |

## Deploying

See [DEPLOY.md](DEPLOY.md) for the complete beginner guide (GitHub + Vercel).

## License

MIT
