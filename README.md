# myjq

A small, **from-scratch** JSON parser and `jq`-style query tool, written in
modern C++17. It reads JSON from stdin or a file, parses it with a hand-written
lexer and recursive-descent parser, and evaluates a path query against the
result.

```console
$ echo '{"users":[{"name":"neo"},{"name":"trinity"}]}' | myjq '.users[0].name'
"neo"
```

> **Hard constraint honored:** there is **no third-party JSON library**. The
> lexer and parser are written by hand — that is the whole point of the project.
> The only external dependency is [Catch2](https://github.com/catchorg/Catch2),
> used solely for the test suite.

---

## What it does

- Parses the full JSON grammar (RFC 8259): objects, arrays, strings (with every
  escape including `\uXXXX` and surrogate pairs), numbers (integers, decimals,
  negatives, scientific notation), and the `true` / `false` / `null` literals.
- Reports parse errors with **line and column** and a description of what was
  expected (`unexpected ',' ... expected a JSON value`).
- Rejects malformed input: trailing commas, missing colons, unclosed brackets,
  bare/typo'd literals, trailing garbage, control characters in strings, bad
  escapes.
- Pretty-prints (or compact-prints) a parsed document so `parse → print`
  round-trips.
- Evaluates a query path against the tree and prints the result(s).

---

## Building

### Requirements

| Tool     | Minimum version | Why |
|----------|-----------------|-----|
| CMake    | 3.14            | `FetchContent_MakeAvailable` |
| A C++17 compiler with library support for `<variant>`, `<optional>`, and **floating-point** `std::from_chars`/`std::to_chars` | GCC 11+, Clang 12+ (with libc++ or a recent libstdc++), or MSVC 2019 16.4+ | the value type and number conversion |
| Git      | any             | CMake fetches Catch2 over the network on the first configure |

> ⚠️ Floating-point `std::from_chars`/`std::to_chars` are the sharp edge on
> older toolchains: GCC only gained them in **GCC 11**, and older MinGW builds
> (e.g. GCC 6/8) lack `<variant>` entirely. If your default compiler is old,
> point CMake at a newer one with `-DCMAKE_CXX_COMPILER=...`.

### Configure, build, test

```bash
# from the project root
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build

# run the test suite (either invocation works)
./build/myjq_tests          # Catch2 runner directly
ctest --test-dir build      # via CTest

# optional throughput benchmark
./build/myjq_bench 2000000 25
```

The build produces:

| Target       | What it is                              |
|--------------|-----------------------------------------|
| `myjq`       | the command-line executable             |
| `myjq_lib`   | the engine as a static library          |
| `myjq_tests` | the Catch2 test suite                   |
| `myjq_bench` | the optional benchmark harness          |

### Windows / MinGW note

On MinGW the build **statically links** the GCC/C++/pthread runtimes
(`-static -static-libgcc -static-libstdc++`, applied automatically in
`CMakeLists.txt`). This makes the executables self-contained *and* avoids a real
hazard: a dynamically-linked MinGW binary will happily load whatever
`libstdc++-6.dll` / `libgcc_s_seh-1.dll` appears first on the system `PATH`. If
an older, ABI-incompatible MinGW install (e.g. a legacy `C:\MinGW`) is on `PATH`,
the wrong runtime gets loaded and the heap is silently corrupted at run time —
an intermittent crash that has nothing to do with the program logic. Static
linking removes that failure mode. (If you build by hand instead of via CMake,
pass those same flags, or make sure the matching runtime DLLs are found first.)

---

## Usage

```
myjq [options] <query> [file]
cat data.json | myjq <query>
```

Reads JSON from `file` if given, otherwise from stdin, evaluates the query, and
prints each result on its own line.

### Options

| Flag              | Effect                                                     |
|-------------------|------------------------------------------------------------|
| `-c`, `--compact` | print each result on a single line (no indentation)        |
| `-r`, `--raw`     | for string results, print the raw text without quotes      |
| `-h`, `--help`    | show help and exit                                         |

### Query syntax

| Syntax      | Meaning                                                        |
|-------------|---------------------------------------------------------------|
| `.`         | identity — the whole input                                     |
| `.key`      | object field access                                            |
| `.a.b.c`    | chaining                                                       |
| `[n]`       | array index; **negative counts from the end** (`[-1]` = last) |
| `.[]`, `[]` | iterate every array element / every object value              |
| `\| length` | the `length` builtin                                           |

`length` returns the element count for arrays/objects, the **Unicode
code-point** count for strings, `|x|` for numbers, and `0` for null.

### Examples

```console
$ echo '{"a":[1,2,3]}' | myjq '.a[0]'
1

$ echo '{"a":[1,2,3]}' | myjq '.a | length'
3

$ echo '{"a":[1,2,3]}' | myjq -c '.a'
[1,2,3]

$ echo '[{"n":"x"},{"n":"y"}]' | myjq -r '.[].n'
x
y

$ echo '{"user":{"name":"neo"}}' | myjq '.user.name'
"neo"

$ myjq '.version' package.json          # read from a file argument
```

### Exit codes

| Code | Meaning                         |
|------|---------------------------------|
| 0    | success                         |
| 2    | bad command line                |
| 3    | input was not valid JSON        |
| 4    | query was invalid or unmatched  |
| 5    | could not read the input        |

---

## How It Works

The tool is a classic four-stage pipeline. Each stage has one job and hands a
cleaner representation to the next:

```
raw bytes ──▶ Lexer ──▶ tokens ──▶ Parser ──▶ JsonValue tree ──▶ Query ──▶ results ──▶ Printer ──▶ text
```

### 1. Lexer (`src/lexer.cpp`)

The lexer walks the input one character at a time and groups characters into
**tokens** — the smallest meaningful units. It knows that `{`, `"hi"`, and
`-1.5e3` are three different things, but it knows nothing about grammar. It:

- skips whitespace,
- recognizes the structural characters `{ } [ ] : ,`,
- scans strings, **decoding** escape sequences (including `\uXXXX` with UTF-16
  surrogate pairs re-encoded as UTF-8),
- scans numbers by validating the JSON number shape, then converting the slice
  with `std::from_chars`,
- matches the `true` / `false` / `null` keywords,
- tracks line/column so every token — and therefore every error — has a
  precise position.

It is *pull-based*: the parser asks for the next token with `peek()` /`next()`.

### 2. Parser (`src/parser.cpp`)

A **recursive-descent** parser: one function per grammar rule, and the functions
call each other exactly the way the grammar rules refer to each other.

```
value  -> object | array | string | number | 'true' | 'false' | 'null'
object -> '{' ( string ':' value ( ',' ... )* )? '}'
array  -> '[' ( value ( ',' value )* )? ']'
```

`parse_array` calls `parse_value`, which — for a nested list — calls
`parse_array` again. The **C++ call stack mirrors the nesting depth** of the
document, so nesting is handled for free. The parser is where malformed input is
caught: trailing commas, missing colons, non-string keys, unclosed brackets, and
leftover content after the top-level value.

### 3. The value tree (`include/myjq/json_value.hpp`)

A parsed document is a recursive tree of `JsonValue`. Each node holds exactly one
of six things, modeled with a `std::variant`:

```cpp
std::variant<std::nullptr_t, bool, double, std::string,
             std::vector<JsonValue>,           // array
             std::map<std::string, JsonValue>> // object
```

The variant *is* the type tag — there is no separate enum to keep in sync, and
you cannot read a value as the wrong type without either checking first or
getting a `std::bad_variant_access`. Traversal uses `std::visit`.

### 4. Query evaluator (`src/query.cpp`)

A query string like `.users[0].name` is **compiled once** into a flat list of
steps (`Field "users"`, `Index 0`, `Field "name"`), then evaluated by walking the
tree. Evaluation carries a *stream* of values rather than a single value, because
`.[]` can fan one input out into many. Missing keys, out-of-range indices, and
type mismatches raise clear errors.

### 5. Printer (`src/printer.cpp`)

The mirror image of the parser: it serializes a `JsonValue` back to text, either
pretty (indented) or compact. Strings are re-escaped, valid UTF-8 is passed
through untouched, and integral numbers print without a spurious `.0`. Because it
is the exact inverse of the parser, `parse → print → parse` yields an equal tree
(enforced by `tests/test_roundtrip.cpp`).

---

## Project layout

```
jqlite/
├── CMakeLists.txt          # build: library, CLI, tests (FetchContent Catch2), bench
├── README.md               # this file
├── STUDY.md                # deep-dive walkthrough + interview Q&A
├── include/myjq/           # public headers
│   ├── error.hpp           #   ParseError / QueryError
│   ├── json_value.hpp      #   the variant-based value tree
│   ├── lexer.hpp           #   token types + Lexer
│   ├── parser.hpp          #   parse()
│   ├── printer.hpp         #   to_json()
│   ├── query.hpp           #   Query::compile / evaluate
│   └── cli.hpp             #   run_cli()
├── src/                    # implementations (one TU per component)
│   ├── json_value.cpp
│   ├── lexer.cpp
│   ├── parser.cpp
│   ├── printer.cpp
│   ├── query.cpp
│   ├── cli.cpp
│   └── main.cpp            # tiny entry-point shim
├── tests/                  # Catch2 suite (50+ cases)
│   ├── test_lexer.cpp
│   ├── test_parser.cpp
│   ├── test_printer.cpp
│   ├── test_query.cpp
│   └── test_roundtrip.cpp
└── bench/
    └── bench.cpp           # throughput benchmark
```

See **[STUDY.md](STUDY.md)** for a data-flow walkthrough, the key design
concepts, and 20+ interview-style questions with answers.
