//
// test_lexer.cpp — the scanner in isolation.
//
// We test the lexer directly (rather than only through the parser) so that
// tokenization bugs are pinned to the tokenizer. Each test drives Lexer::next()
// and inspects the token type / decoded text / position.
//
#include <catch2/catch_test_macros.hpp>

#include "myjq/error.hpp"
#include "myjq/lexer.hpp"

#include <vector>

using namespace myjq;

// Helper: lex an entire input into a vector of tokens (excluding EndOfInput).
static std::vector<Token> lex_all(std::string_view src) {
    Lexer lexer(src);
    std::vector<Token> tokens;
    while (true) {
        Token t = lexer.next();
        if (t.type == TokenType::EndOfInput) break;
        tokens.push_back(std::move(t));
    }
    return tokens;
}

TEST_CASE("lexer: structural characters", "[lexer]") {
    auto toks = lex_all("{}[]:,");
    REQUIRE(toks.size() == 6);
    CHECK(toks[0].type == TokenType::LBrace);
    CHECK(toks[1].type == TokenType::RBrace);
    CHECK(toks[2].type == TokenType::LBracket);
    CHECK(toks[3].type == TokenType::RBracket);
    CHECK(toks[4].type == TokenType::Colon);
    CHECK(toks[5].type == TokenType::Comma);
}

TEST_CASE("lexer: whitespace is skipped and positions tracked", "[lexer]") {
    auto toks = lex_all("  \n  {\n    }");
    REQUIRE(toks.size() == 2);
    CHECK(toks[0].type == TokenType::LBrace);
    CHECK(toks[0].line == 2);
    CHECK(toks[0].column == 3);
    CHECK(toks[1].type == TokenType::RBrace);
    CHECK(toks[1].line == 3);
    CHECK(toks[1].column == 5);
}

TEST_CASE("lexer: literals true/false/null", "[lexer]") {
    auto toks = lex_all("true false null");
    REQUIRE(toks.size() == 3);
    CHECK(toks[0].type == TokenType::True);
    CHECK(toks[1].type == TokenType::False);
    CHECK(toks[2].type == TokenType::Null);
}

TEST_CASE("lexer: malformed literal reports position", "[lexer][error]") {
    CHECK_THROWS_AS(lex_all("tru"), ParseError);
    CHECK_THROWS_AS(lex_all("nul"), ParseError);
    CHECK_THROWS_AS(lex_all("fales"), ParseError);
}

TEST_CASE("lexer: simple string", "[lexer][string]") {
    auto toks = lex_all(R"("hello")");
    REQUIRE(toks.size() == 1);
    CHECK(toks[0].type == TokenType::String);
    CHECK(toks[0].text == "hello");
}

TEST_CASE("lexer: all two-character escapes", "[lexer][string]") {
    auto toks = lex_all(R"("\"\\\/\b\f\n\r\t")");
    REQUIRE(toks.size() == 1);
    CHECK(toks[0].text == "\"\\/\b\f\n\r\t");
}

TEST_CASE("lexer: unicode escape in BMP", "[lexer][string][unicode]") {
    // U+00E9 é -> UTF-8 0xC3 0xA9
    auto toks = lex_all(R"("café")");
    REQUIRE(toks.size() == 1);
    CHECK(toks[0].text == "caf\xC3\xA9");
}

TEST_CASE("lexer: unicode surrogate pair", "[lexer][string][unicode]") {
    // U+1F600 😀 encoded as surrogate pair 😀 -> 4-byte UTF-8
    auto toks = lex_all(R"("😀")");
    REQUIRE(toks.size() == 1);
    CHECK(toks[0].text == "\xF0\x9F\x98\x80");
}

TEST_CASE("lexer: bad escape sequences", "[lexer][string][error]") {
    CHECK_THROWS_AS(lex_all(R"("\x")"), ParseError);        // unknown escape
    CHECK_THROWS_AS(lex_all(R"("\u12")"), ParseError);      // truncated \u
    CHECK_THROWS_AS(lex_all(R"("\uZZZZ")"), ParseError);    // bad hex
    CHECK_THROWS_AS(lex_all(R"("\uD83D")"), ParseError);    // lone high surrogate
    CHECK_THROWS_AS(lex_all(R"("\uDE00")"), ParseError);    // lone low surrogate
}

TEST_CASE("lexer: unterminated string", "[lexer][string][error]") {
    CHECK_THROWS_AS(lex_all(R"("open)"), ParseError);
}

TEST_CASE("lexer: raw control char in string is rejected", "[lexer][string][error]") {
    std::string with_newline = "\"line\nbreak\"";
    CHECK_THROWS_AS(lex_all(with_newline), ParseError);
}

TEST_CASE("lexer: numbers in every format", "[lexer][number]") {
    struct Case { const char* src; double value; };
    Case cases[] = {
        {"0", 0.0},         {"-0", 0.0},        {"42", 42.0},
        {"-42", -42.0},     {"3.14", 3.14},     {"-3.14", -3.14},
        {"1e3", 1000.0},    {"1E3", 1000.0},    {"1.5e-3", 0.0015},
        {"2.5e+2", 250.0},  {"0.5", 0.5},       {"123456789", 123456789.0},
    };
    for (const auto& c : cases) {
        auto toks = lex_all(c.src);
        REQUIRE(toks.size() == 1);
        CHECK(toks[0].type == TokenType::Number);
        CHECK(toks[0].number == c.value);
    }
}

TEST_CASE("lexer: malformed numbers", "[lexer][number][error]") {
    CHECK_THROWS_AS(lex_all("1."), ParseError);    // no digits after point
    CHECK_THROWS_AS(lex_all("1e"), ParseError);    // no exponent digits
    CHECK_THROWS_AS(lex_all("-"), ParseError);     // lone minus
    CHECK_THROWS_AS(lex_all(".5"), ParseError);    // leading dot is not a number
}

TEST_CASE("lexer: leading zero tokenizes as two numbers", "[lexer][number]") {
    // At the token level "0" is a complete number and "1" is another; it is the
    // parser that rejects "01" as a single malformed value (trailing content).
    auto toks = lex_all("01");
    REQUIRE(toks.size() == 2);
    CHECK(toks[0].number == 0.0);
    CHECK(toks[1].number == 1.0);
}

TEST_CASE("lexer: peek does not consume", "[lexer]") {
    Lexer lexer("[1]");
    CHECK(lexer.peek().type == TokenType::LBracket);
    CHECK(lexer.peek().type == TokenType::LBracket); // still the same
    CHECK(lexer.next().type == TokenType::LBracket); // now consumed
    CHECK(lexer.peek().type == TokenType::Number);
}
