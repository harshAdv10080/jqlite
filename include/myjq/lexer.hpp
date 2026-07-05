#pragma once
//
// lexer.hpp — the tokenizer (scanner).
//
// The lexer's single job is to turn a flat run of characters into a stream of
// meaningful tokens: it knows that `{`, a quoted string, and `-1.5e3` are three
// different *things*, but it knows nothing about grammar (it does not care that
// a value cannot legally follow another value). Keeping that knowledge out of
// the lexer is what lets the parser stay small — see STUDY.md, "why lex and
// parse are separate".
//
#include <string>
#include <string_view>

namespace myjq {

enum class TokenType {
    LBrace,      // {
    RBrace,      // }
    LBracket,    // [
    RBracket,    // ]
    Colon,       // :
    Comma,       // ,
    String,      // "..."   (Token::text holds the *decoded* value)
    Number,      // 42, -1.5e3, ...  (Token::text holds the raw source slice,
                 //                   Token::number holds the parsed double)
    True,        // true
    False,       // false
    Null,        // null
    EndOfInput   // synthetic token emitted once the source is exhausted
};

// A readable name for a token type, used in parser error messages.
const char* token_type_name(TokenType type);

struct Token {
    TokenType   type;
    std::string text;        // decoded string / raw number / keyword text
    double      number = 0;  // populated only for Number tokens
    int         line = 1;    // 1-based, for error reporting
    int         column = 1;  // 1-based, points at the token's first character
};

// A pull-based scanner. The parser drives it with peek()/next(), which is the
// natural fit for recursive descent: you look at the next token to decide which
// grammar rule applies, then consume it.
class Lexer {
public:
    explicit Lexer(std::string_view source);

    // Return the next token without consuming it. Repeated calls return the
    // same token. Lexing errors surface here as a thrown ParseError.
    const Token& peek();

    // Consume and return the next token.
    Token next();

private:
    // --- low-level cursor helpers ---
    bool at_end() const;
    char current() const;    // char at cursor, or '\0' at end
    char advance();          // consume one char, updating line/column
    void skip_whitespace();

    // --- token scanners (each assumes the cursor is at the token start) ---
    Token scan_string();
    Token scan_number();
    Token scan_keyword();    // true / false / null

    // Decode a single JSON escape sequence (cursor is just past the backslash)
    // and append the result to `out`. Handles \uXXXX including surrogate pairs.
    void scan_escape(std::string& out);

    [[noreturn]] void error(const std::string& message) const;

    std::string_view source_;
    std::size_t      pos_ = 0;   // byte offset of the cursor
    int              line_ = 1;
    int              column_ = 1;

    // one-token lookahead cache backing peek()
    bool  has_peeked_ = false;
    Token peeked_;
};

} // namespace myjq
