#pragma once
//
// printer.hpp — serialize a JsonValue tree back to JSON text.
//
// The printer is the mirror image of the parser: parse turns text into a tree,
// print turns a tree back into text. Together they must round-trip — parse then
// print then parse again yields an equal tree (see tests/test_roundtrip.cpp).
//
#include <string>

#include "myjq/json_value.hpp"

namespace myjq {

struct PrintOptions {
    bool pretty = true;  // true: indented multi-line; false: compact single line
    int  indent = 2;     // spaces per level when pretty
};

// Serialize `value` to a JSON string according to `options`.
std::string to_json(const JsonValue& value, const PrintOptions& options = {});

// Escape a raw string as a JSON string literal, including the surrounding
// quotes. Exposed because the CLI's non-raw output and the printer share it.
std::string escape_json_string(const std::string& raw);

} // namespace myjq
