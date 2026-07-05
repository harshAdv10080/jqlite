//
// bench.cpp — a small, self-contained throughput benchmark.
//
// It generates a synthetic JSON document of a requested size, parses it many
// times, and reports MB/s and parses/second. There is no external reference
// parser to compare against (that would mean adding a dependency the project
// forbids), so this measures *our* parser's absolute throughput — useful for
// spotting regressions when you change the lexer or parser.
//
// Usage:
//   myjq_bench [approx_size_bytes] [iterations]
//   myjq_bench 5000000 20
//
#include "myjq/parser.hpp"
#include "myjq/printer.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

// Build a repetitive-but-realistic document of roughly `target_bytes` bytes:
// an array of small objects with strings, numbers, nested arrays and escapes.
std::string make_document(std::size_t target_bytes) {
    const std::string record =
        R"({"id":123456,"name":"record \"quoted\"","active":true,)"
        R"("score":-3.14159e2,"tags":["alpha","beta","gamma"],)"
        R"("meta":{"nested":[1,2,3,null],"unicode":"café 😀"}})";

    std::string out = "[";
    bool first = true;
    while (out.size() < target_bytes) {
        if (!first) out.push_back(',');
        out += record;
        first = false;
    }
    out.push_back(']');
    return out;
}

double seconds_since(std::chrono::steady_clock::time_point start) {
    auto end = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(end - start).count();
}

} // namespace

int main(int argc, char** argv) {
    std::size_t target_bytes = (argc > 1) ? std::strtoull(argv[1], nullptr, 10) : 2'000'000;
    int iterations = (argc > 2) ? std::atoi(argv[2]) : 25;
    if (iterations < 1) iterations = 1;

    std::string doc = make_document(target_bytes);
    std::cout << "Document size: " << doc.size() << " bytes\n";
    std::cout << "Iterations:    " << iterations << "\n\n";

    // Warm up (populate caches, page in memory) without timing.
    volatile std::size_t sink = 0;
    {
        myjq::JsonValue v = myjq::parse(doc);
        sink += v.as_array().size();
    }

    // --- Timed parse loop ---
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i) {
        myjq::JsonValue v = myjq::parse(doc);
        sink += v.as_array().size();   // keep the result live so it isn't elided
    }
    double elapsed = seconds_since(start);

    double total_mb = (static_cast<double>(doc.size()) * iterations) / (1024.0 * 1024.0);
    std::cout << "Parse:\n";
    std::cout << "  total time:  " << elapsed << " s\n";
    std::cout << "  throughput:  " << (total_mb / elapsed) << " MB/s\n";
    std::cout << "  rate:        " << (iterations / elapsed) << " parses/s\n";

    (void)sink;
    return 0;
}
