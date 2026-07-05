//
// cli.cpp — argument parsing, I/O, and wiring the pipeline together.
//
//   raw text --lexer--> tokens --parser--> JsonValue --query--> results --printer--> stdout
//
#include "myjq/cli.hpp"

#include "myjq/error.hpp"
#include "myjq/parser.hpp"
#include "myjq/printer.hpp"
#include "myjq/query.hpp"

#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace myjq {
namespace {

void print_usage(std::ostream& os) {
    os <<
        "myjq — a hand-written JSON parser and jq-style query tool\n"
        "\n"
        "Usage:\n"
        "  myjq [options] <query> [file]\n"
        "  cat data.json | myjq <query>\n"
        "\n"
        "Reads JSON from <file> if given, otherwise from stdin, evaluates the\n"
        "query against it, and prints each result.\n"
        "\n"
        "Options:\n"
        "  -c, --compact    print each result on a single line (no indentation)\n"
        "  -r, --raw        for string results, print the raw text without quotes\n"
        "  -h, --help       show this help and exit\n"
        "\n"
        "Query syntax:\n"
        "  .            the whole input          .key        object field\n"
        "  [n]          array index (negative    .[]         iterate array/object\n"
        "               counts from the end)     | length    length builtin\n"
        "\n"
        "Examples:\n"
        "  echo '{\"a\":[1,2,3]}'      | myjq '.a[0]'          => 1\n"
        "  echo '{\"a\":[1,2,3]}'      | myjq '.a | length'    => 3\n"
        "  echo '[{\"n\":\"x\"},{\"n\":\"y\"}]' | myjq -r '.[].n'  => x\\n y\n";
}

// Slurp an entire stream into a string.
std::string read_all(std::istream& in) {
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// The parsed command line.
struct Options {
    bool                       compact = false;
    bool                       raw = false;
    std::string                query;
    std::optional<std::string> file;   // absent => read stdin
};

// Parse argv into Options. Returns nullopt and prints a message if the command
// line is malformed or help was requested (caller maps that to an exit code).
std::optional<Options> parse_args(int argc, char** argv, int& help_exit) {
    Options opts;
    std::vector<std::string> positionals;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            print_usage(std::cout);
            help_exit = ExitCode::Ok;
            return std::nullopt;
        } else if (arg == "-c" || arg == "--compact") {
            opts.compact = true;
        } else if (arg == "-r" || arg == "--raw") {
            opts.raw = true;
        } else if (!arg.empty() && arg[0] == '-' && arg != "-") {
            std::cerr << "myjq: unknown option '" << arg << "'\n";
            print_usage(std::cerr);
            help_exit = ExitCode::UsageError;
            return std::nullopt;
        } else {
            positionals.emplace_back(arg);
        }
    }

    if (positionals.empty()) {
        std::cerr << "myjq: no query given\n";
        print_usage(std::cerr);
        help_exit = ExitCode::UsageError;
        return std::nullopt;
    }
    if (positionals.size() > 2) {
        std::cerr << "myjq: too many arguments\n";
        help_exit = ExitCode::UsageError;
        return std::nullopt;
    }

    opts.query = positionals[0];
    if (positionals.size() == 2) {
        opts.file = positionals[1];
    }
    return opts;
}

} // namespace

int run_cli(int argc, char** argv) {
    int help_exit = ExitCode::Ok;
    std::optional<Options> maybe_opts = parse_args(argc, argv, help_exit);
    if (!maybe_opts) {
        return help_exit;
    }
    const Options& opts = *maybe_opts;

    // --- 1. Read the input text -------------------------------------------
    std::string source;
    if (opts.file) {
        std::ifstream file(*opts.file, std::ios::binary);
        if (!file) {
            std::cerr << "myjq: cannot open file '" << *opts.file << "'\n";
            return ExitCode::IoError;
        }
        source = read_all(file);
    } else {
        source = read_all(std::cin);
    }

    // --- 2. Compile the query (fail fast before parsing a huge document) ---
    Query query;
    try {
        query = Query::compile(opts.query);
    } catch (const QueryError& e) {
        std::cerr << "myjq: " << e.what() << "\n";
        return ExitCode::QueryFailed;
    }

    // --- 3. Parse the JSON ------------------------------------------------
    JsonValue document;
    try {
        document = parse(source);
    } catch (const ParseError& e) {
        std::cerr << "myjq: parse error at line " << e.line() << " col "
                  << e.column() << ": " << e.what() << "\n";
        return ExitCode::JsonError;
    }

    // --- 4. Evaluate -------------------------------------------------------
    std::vector<JsonValue> results;
    try {
        results = query.evaluate(document);
    } catch (const QueryError& e) {
        std::cerr << "myjq: " << e.what() << "\n";
        return ExitCode::QueryFailed;
    }

    // --- 5. Print ----------------------------------------------------------
    PrintOptions print_opts;
    print_opts.pretty = !opts.compact;
    for (const JsonValue& result : results) {
        if (opts.raw && result.is_string()) {
            std::cout << result.as_string() << "\n";
        } else {
            std::cout << to_json(result, print_opts) << "\n";
        }
    }
    return ExitCode::Ok;
}

} // namespace myjq
