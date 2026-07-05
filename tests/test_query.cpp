//
// test_query.cpp — compiling and evaluating queries.
//
#include <catch2/catch_test_macros.hpp>

#include "myjq/error.hpp"
#include "myjq/parser.hpp"
#include "myjq/query.hpp"

using namespace myjq;

// Evaluate a query against a JSON literal, returning the result stream.
static std::vector<JsonValue> run(const std::string& json, const std::string& q) {
    return Query::compile(q).evaluate(parse(json));
}

// Convenience for the common single-result case.
static JsonValue one(const std::string& json, const std::string& q) {
    auto r = run(json, q);
    REQUIRE(r.size() == 1);
    return r.front();
}

TEST_CASE("query: identity", "[query]") {
    CHECK(one("42", ".").as_number() == 42);
    CHECK(one(R"({"a":1})", ".").is_object());
}

TEST_CASE("query: single field", "[query]") {
    CHECK(one(R"({"name":"neo"})", ".name").as_string() == "neo");
}

TEST_CASE("query: chained fields", "[query]") {
    CHECK(one(R"({"a":{"b":{"c":9}}})", ".a.b.c").as_number() == 9);
}

TEST_CASE("query: array index", "[query]") {
    CHECK(one("[10,20,30]", "[0]").as_number() == 10);
    CHECK(one("[10,20,30]", "[2]").as_number() == 30);
}

TEST_CASE("query: negative array index", "[query]") {
    CHECK(one("[10,20,30]", "[-1]").as_number() == 30);
    CHECK(one("[10,20,30]", "[-3]").as_number() == 10);
}

TEST_CASE("query: field then index then field", "[query]") {
    std::string json = R"({"users":[{"name":"a"},{"name":"b"}]})";
    CHECK(one(json, ".users[0].name").as_string() == "a");
    CHECK(one(json, ".users[1].name").as_string() == "b");
    CHECK(one(json, ".users[-1].name").as_string() == "b");
}

TEST_CASE("query: iterate array", "[query][iterate]") {
    auto r = run("[1,2,3]", ".[]");
    REQUIRE(r.size() == 3);
    CHECK(r[0].as_number() == 1);
    CHECK(r[2].as_number() == 3);
}

TEST_CASE("query: iterate without leading dot", "[query][iterate]") {
    auto r = run("[1,2,3]", "[]");
    REQUIRE(r.size() == 3);
}

TEST_CASE("query: iterate object yields values", "[query][iterate]") {
    auto r = run(R"({"a":1,"b":2})", ".[]");
    REQUIRE(r.size() == 2);
    // std::map orders keys, so values come out in key order: a, b.
    CHECK(r[0].as_number() == 1);
    CHECK(r[1].as_number() == 2);
}

TEST_CASE("query: iterate then field", "[query][iterate]") {
    std::string json = R"([{"n":"x"},{"n":"y"},{"n":"z"}])";
    auto r = run(json, ".[].n");
    REQUIRE(r.size() == 3);
    CHECK(r[0].as_string() == "x");
    CHECK(r[2].as_string() == "z");
}

TEST_CASE("query: iterate empty array yields nothing", "[query][iterate]") {
    auto r = run("[]", ".[]");
    CHECK(r.empty());
}

TEST_CASE("query: length of array/object/string", "[query][length]") {
    CHECK(one("[1,2,3,4]", "length").as_number() == 4);
    CHECK(one(R"({"a":1,"b":2})", "length").as_number() == 2);
    CHECK(one(R"("hello")", "length").as_number() == 5);
}

TEST_CASE("query: length counts unicode code points", "[query][length][unicode]") {
    // "café" is 4 code points even though it is 5 UTF-8 bytes.
    CHECK(one(R"("café")", "length").as_number() == 4);
}

TEST_CASE("query: length of null is zero, number is absolute value", "[query][length]") {
    CHECK(one("null", "length").as_number() == 0);
    CHECK(one("-7.5", "length").as_number() == 7.5);
}

TEST_CASE("query: length via pipe after a path", "[query][length]") {
    CHECK(one(R"({"a":[1,2,3]})", ".a | length").as_number() == 3);
}

TEST_CASE("query: pipe applies length to each iterated element", "[query][length]") {
    auto r = run(R"([[1],[1,2],[1,2,3]])", ".[] | length");
    REQUIRE(r.size() == 3);
    CHECK(r[0].as_number() == 1);
    CHECK(r[1].as_number() == 2);
    CHECK(r[2].as_number() == 3);
}

// --- Error cases -----------------------------------------------------------

TEST_CASE("query: missing field is an error", "[query][error]") {
    CHECK_THROWS_AS(run(R"({"a":1})", ".b"), QueryError);
}

TEST_CASE("query: index out of range is an error", "[query][error]") {
    CHECK_THROWS_AS(run("[1,2]", "[5]"), QueryError);
    CHECK_THROWS_AS(run("[1,2]", "[-3]"), QueryError);
}

TEST_CASE("query: type mismatches are errors", "[query][error]") {
    CHECK_THROWS_AS(run("[1,2]", ".name"), QueryError);   // index array with field
    CHECK_THROWS_AS(run(R"({"a":1})", "[0]"), QueryError);// index object with number
    CHECK_THROWS_AS(run("42", ".[]"), QueryError);        // iterate a scalar
    CHECK_THROWS_AS(run("true", "length"), QueryError);   // length of boolean
}

TEST_CASE("query: syntax errors are rejected at compile time", "[query][error]") {
    CHECK_THROWS_AS(Query::compile(".["), QueryError);       // unclosed bracket
    CHECK_THROWS_AS(Query::compile("[abc]"), QueryError);    // non-integer index
    CHECK_THROWS_AS(Query::compile("foo"), QueryError);      // bare word
    CHECK_THROWS_AS(Query::compile(".a |"), QueryError);     // dangling pipe
}
