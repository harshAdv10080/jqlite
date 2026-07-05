#pragma once
//
// error.hpp — the two exception types used throughout the engine.
//
// We deliberately keep these tiny and header-only. Both derive from
// std::runtime_error so any generic `catch (const std::exception&)` still
// works, but the CLI catches them individually to map each onto a distinct
// process exit code (see cli.cpp).
//
#include <stdexcept>
#include <string>

namespace myjq {

// Thrown by the lexer and parser. Carries a 1-based line/column so error
// messages can point precisely at the offending byte in the source text.
class ParseError : public std::runtime_error {
public:
    ParseError(const std::string& message, int line, int column)
        : std::runtime_error(message), line_(line), column_(column) {}

    int line() const noexcept { return line_; }
    int column() const noexcept { return column_; }

private:
    int line_;
    int column_;
};

// Thrown by the query compiler and evaluator. A query error is about the
// *shape* of the data ("index out of range", "not an object"), not about a
// byte position, so it does not carry line/column.
class QueryError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

} // namespace myjq
