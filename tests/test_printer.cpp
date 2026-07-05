//
// test_printer.cpp — serialization back to JSON text.
//
#include <catch2/catch_test_macros.hpp>

#include "myjq/parser.hpp"
#include "myjq/printer.hpp"

using namespace myjq;

static std::string compact(const JsonValue& v) {
    PrintOptions o;
    o.pretty = false;
    return to_json(v, o);
}

TEST_CASE("printer: scalars", "[printer]") {
    CHECK(compact(JsonValue(nullptr)) == "null");
    CHECK(compact(JsonValue(true)) == "true");
    CHECK(compact(JsonValue(false)) == "false");
    CHECK(compact(JsonValue(std::string("hi"))) == "\"hi\"");
}

TEST_CASE("printer: integral doubles print without a decimal point", "[printer][number]") {
    CHECK(compact(JsonValue(42.0)) == "42");
    CHECK(compact(JsonValue(-7.0)) == "-7");
    CHECK(compact(JsonValue(0.0)) == "0");
}

TEST_CASE("printer: fractional numbers round-trip", "[printer][number]") {
    CHECK(compact(JsonValue(3.14)) == "3.14");
    CHECK(compact(JsonValue(0.5)) == "0.5");
}

TEST_CASE("printer: string escaping", "[printer][string]") {
    CHECK(compact(JsonValue(std::string("a\"b"))) == "\"a\\\"b\"");
    CHECK(compact(JsonValue(std::string("tab\there"))) == "\"tab\\there\"");
    CHECK(compact(JsonValue(std::string("new\nline"))) == "\"new\\nline\"");
    // A raw control character (0x01) becomes .
    CHECK(compact(JsonValue(std::string("\x01"))) == "\"\\u0001\"");
}

TEST_CASE("printer: valid UTF-8 passes through unescaped", "[printer][unicode]") {
    // "café" as UTF-8 bytes should be emitted verbatim, not re-escaped.
    CHECK(compact(JsonValue(std::string("caf\xC3\xA9"))) == "\"caf\xC3\xA9\"");
}

TEST_CASE("printer: compact array and object", "[printer]") {
    CHECK(compact(parse("[1,2,3]")) == "[1,2,3]");
    CHECK(compact(parse(R"({"a":1,"b":2})")) == R"({"a":1,"b":2})");
}

TEST_CASE("printer: object keys are emitted in sorted order", "[printer][object]") {
    // std::map keeps keys sorted, so output order is deterministic.
    CHECK(compact(parse(R"({"b":1,"a":2})")) == R"({"a":2,"b":1})");
}

TEST_CASE("printer: pretty output has indentation and newlines", "[printer]") {
    JsonValue v = parse(R"({"a":[1,2]})");
    std::string pretty = to_json(v);   // default pretty
    CHECK(pretty ==
        "{\n"
        "  \"a\": [\n"
        "    1,\n"
        "    2\n"
        "  ]\n"
        "}");
}

TEST_CASE("printer: empty containers are compact even when pretty", "[printer]") {
    CHECK(to_json(parse("[]")) == "[]");
    CHECK(to_json(parse("{}")) == "{}");
    CHECK(to_json(parse(R"({"a":[]})")) == "{\n  \"a\": []\n}");
}
