//
// test_parser.cpp — the recursive-descent parser.
//
// Covers every value type, nesting, and — importantly — a battery of malformed
// inputs, asserting the parser rejects them with a ParseError carrying a
// position.
//
#include <catch2/catch_test_macros.hpp>

#include "myjq/error.hpp"
#include "myjq/parser.hpp"

using namespace myjq;

TEST_CASE("parser: scalar values", "[parser]") {
    CHECK(parse("null").is_null());
    CHECK(parse("true").as_bool() == true);
    CHECK(parse("false").as_bool() == false);
    CHECK(parse("42").as_number() == 42.0);
    CHECK(parse("-1.5e2").as_number() == -150.0);
    CHECK(parse(R"("hi")").as_string() == "hi");
}

TEST_CASE("parser: empty containers", "[parser]") {
    CHECK(parse("[]").as_array().empty());
    CHECK(parse("{}").as_object().empty());
    CHECK(parse("  [ ]  ").as_array().empty());
    CHECK(parse("  { }  ").as_object().empty());
}

TEST_CASE("parser: flat array", "[parser][array]") {
    JsonValue v = parse("[1, 2, 3]");
    REQUIRE(v.is_array());
    REQUIRE(v.as_array().size() == 3);
    CHECK(v.as_array()[0].as_number() == 1);
    CHECK(v.as_array()[2].as_number() == 3);
}

TEST_CASE("parser: mixed-type array", "[parser][array]") {
    JsonValue v = parse(R"([1, "two", true, null, {"k": 4}])");
    REQUIRE(v.as_array().size() == 5);
    CHECK(v.as_array()[1].as_string() == "two");
    CHECK(v.as_array()[3].is_null());
    CHECK(v.as_array()[4].as_object().at("k").as_number() == 4);
}

TEST_CASE("parser: flat object", "[parser][object]") {
    JsonValue v = parse(R"({"a": 1, "b": 2})");
    REQUIRE(v.is_object());
    CHECK(v.as_object().at("a").as_number() == 1);
    CHECK(v.as_object().at("b").as_number() == 2);
}

TEST_CASE("parser: deeply nested structure", "[parser][nested]") {
    // Exactly the trace requested in STUDY.md: {"a":[1,{"b":2}]}
    JsonValue v = parse(R"({"a":[1,{"b":2}]})");
    REQUIRE(v.is_object());
    const auto& a = v.as_object().at("a").as_array();
    REQUIRE(a.size() == 2);
    CHECK(a[0].as_number() == 1);
    CHECK(a[1].as_object().at("b").as_number() == 2);
}

TEST_CASE("parser: very deep nesting", "[parser][nested]") {
    std::string deep;
    for (int i = 0; i < 50; ++i) deep += "[";
    deep += "7";
    for (int i = 0; i < 50; ++i) deep += "]";
    JsonValue v = parse(deep);
    const JsonValue* cur = &v;
    for (int i = 0; i < 50; ++i) {
        REQUIRE(cur->is_array());
        cur = &cur->as_array()[0];
    }
    CHECK(cur->as_number() == 7);
}

TEST_CASE("parser: duplicate keys keep the last value", "[parser][object]") {
    JsonValue v = parse(R"({"a": 1, "a": 2})");
    CHECK(v.as_object().at("a").as_number() == 2);
}

TEST_CASE("parser: string keys and values with escapes", "[parser][string]") {
    JsonValue v = parse(R"({"key\n": "val\tue"})");
    CHECK(v.as_object().at("key\n").as_string() == "val\tue");
}

// --- Malformed inputs ------------------------------------------------------

TEST_CASE("parser: trailing comma in array", "[parser][error]") {
    CHECK_THROWS_AS(parse("[1, 2, ]"), ParseError);
}

TEST_CASE("parser: trailing comma in object", "[parser][error]") {
    CHECK_THROWS_AS(parse(R"({"a": 1, })"), ParseError);
}

TEST_CASE("parser: missing colon in object", "[parser][error]") {
    CHECK_THROWS_AS(parse(R"({"a" 1})"), ParseError);
}

TEST_CASE("parser: non-string object key", "[parser][error]") {
    CHECK_THROWS_AS(parse("{1: 2}"), ParseError);
}

TEST_CASE("parser: unclosed bracket", "[parser][error]") {
    CHECK_THROWS_AS(parse("[1, 2"), ParseError);
}

TEST_CASE("parser: unclosed brace", "[parser][error]") {
    CHECK_THROWS_AS(parse(R"({"a": 1)"), ParseError);
}

TEST_CASE("parser: bare literal is a valid document", "[parser]") {
    // A single scalar IS a legal JSON document per RFC 8259.
    CHECK(parse("true").as_bool());
}

TEST_CASE("parser: trailing content after value", "[parser][error]") {
    CHECK_THROWS_AS(parse("1 2"), ParseError);
    CHECK_THROWS_AS(parse("{} garbage"), ParseError);
    CHECK_THROWS_AS(parse("01"), ParseError);   // "0" then leftover "1"
}

TEST_CASE("parser: empty input", "[parser][error]") {
    CHECK_THROWS_AS(parse(""), ParseError);
    CHECK_THROWS_AS(parse("   "), ParseError);
}

TEST_CASE("parser: leading UTF-8 BOM is ignored", "[parser]") {
    // Many Windows editors prepend a UTF-8 BOM (EF BB BF); it must not break
    // parsing of an otherwise-valid document.
    std::string with_bom = "\xEF\xBB\xBF{\"a\":1}";
    JsonValue v = parse(with_bom);
    REQUIRE(v.is_object());
    CHECK(v.as_object().at("a").as_number() == 1);
    // A BOM on its own is still empty input.
    CHECK_THROWS_AS(parse("\xEF\xBB\xBF"), ParseError);
}

TEST_CASE("parser: leading comma / stray separators", "[parser][error]") {
    CHECK_THROWS_AS(parse("[, 1]"), ParseError);
    CHECK_THROWS_AS(parse(R"({, "a": 1})"), ParseError);
    CHECK_THROWS_AS(parse("]"), ParseError);
}

TEST_CASE("parser: double comma", "[parser][error]") {
    CHECK_THROWS_AS(parse("[1,,2]"), ParseError);
}

TEST_CASE("parser: error carries a position", "[parser][error]") {
    try {
        parse("{\n  \"a\": ,\n}");
        FAIL("expected a ParseError");
    } catch (const ParseError& e) {
        CHECK(e.line() == 2);        // the offending ',' is on line 2
        CHECK(e.column() > 0);
    }
}
