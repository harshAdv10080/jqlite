//
// test_roundtrip.cpp — the property that ties parser and printer together.
//
// For any valid document, parse -> print -> parse must produce a tree equal to
// the first one. This is a strong end-to-end check: a bug in either the parser
// or the printer will almost always break equality here.
//
#include <catch2/catch_test_macros.hpp>

#include "myjq/parser.hpp"
#include "myjq/printer.hpp"

using namespace myjq;

static void check_roundtrip(const std::string& json) {
    JsonValue first = parse(json);
    std::string printed = to_json(first);
    JsonValue second = parse(printed);
    CHECK(first == second);
    // Printing the second tree must be byte-identical to printing the first,
    // i.e. the serializer is idempotent once the data is in tree form.
    CHECK(to_json(second) == printed);
}

TEST_CASE("roundtrip: scalars", "[roundtrip]") {
    check_roundtrip("null");
    check_roundtrip("true");
    check_roundtrip("false");
    check_roundtrip("0");
    check_roundtrip("-123");
    check_roundtrip("3.14159");
    check_roundtrip("1.5e-10");
    check_roundtrip(R"("a string with \"quotes\" and \n newline")");
}

TEST_CASE("roundtrip: containers", "[roundtrip]") {
    check_roundtrip("[]");
    check_roundtrip("{}");
    check_roundtrip("[1,2,3]");
    check_roundtrip(R"({"a":1,"b":2,"c":3})");
}

TEST_CASE("roundtrip: deeply nested mixed document", "[roundtrip]") {
    check_roundtrip(R"({
        "name": "example",
        "count": 3,
        "active": true,
        "tags": ["a", "b", "c"],
        "nested": {"x": [1, {"y": null}], "z": -2.5e3},
        "unicode": "café 😀"
    })");
}

TEST_CASE("roundtrip: array of objects", "[roundtrip]") {
    check_roundtrip(R"([
        {"id": 1, "ok": true},
        {"id": 2, "ok": false},
        {"id": 3, "ok": null}
    ])");
}
