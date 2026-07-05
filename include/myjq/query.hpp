#pragma once
//
// query.hpp — a small jq-style path language.
//
// A query is compiled once into a flat list of steps, then evaluated against a
// document. Supported syntax:
//
//   .            identity (the whole input)
//   .key         object field access
//   .key.other   chaining
//   [n]          array index (n may be negative: -1 is the last element)
//   .[]          iterate every element of an array, or every value of an object
//   []           same as .[]
//   | length     the length builtin (array/object size, string length,
//                 |number|, or 0 for null)
//
// Example: .users[0].name        .items.[]        .tags | length
//
// Evaluation produces a *stream* of results, not a single value, because .[]
// can fan one input value out into many. The CLI prints one result per line.
//
#include <string>
#include <string_view>
#include <vector>

#include "myjq/json_value.hpp"

namespace myjq {

// One step of a compiled query.
struct QueryStep {
    enum class Kind {
        Field,    // .name           -> field
        Index,    // [3] or [-1]     -> index
        Iterate,  // .[]             (no operand)
        Length    // length          (no operand)
    };

    Kind        kind;
    std::string field;     // valid when kind == Field
    long        index = 0; // valid when kind == Index (may be negative)
};

class Query {
public:
    // Parse a query string into steps. Throws QueryError on syntax errors.
    static Query compile(std::string_view text);

    // Run the compiled query against `root`, returning the result stream.
    // Throws QueryError for genuine mismatches (missing key on an object,
    // index out of range, indexing a non-array, etc.).
    std::vector<JsonValue> evaluate(const JsonValue& root) const;

    const std::vector<QueryStep>& steps() const noexcept { return steps_; }

private:
    std::vector<QueryStep> steps_;
};

} // namespace myjq
