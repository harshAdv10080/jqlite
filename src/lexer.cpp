//
// lexer.cpp — implementation of the hand-written scanner.
//
#include "myjq/lexer.hpp"

#include "myjq/error.hpp"

#include <array>
#include <cctype>
#include <charconv>   // std::from_chars
#include <string>

namespace myjq {

const char* token_type_name(TokenType type) {
    switch (type) {
        case TokenType::LBrace:     return "'{'";
        case TokenType::RBrace:     return "'}'";
        case TokenType::LBracket:   return "'['";
        case TokenType::RBracket:   return "']'";
        case TokenType::Colon:      return "':'";
        case TokenType::Comma:      return "','";
        case TokenType::String:     return "string";
        case TokenType::Number:     return "number";
        case TokenType::True:       return "'true'";
        case TokenType::False:      return "'false'";
        case TokenType::Null:       return "'null'";
        case TokenType::EndOfInput: return "end of input";
    }
    return "token";
}

// Encode a Unicode code point as UTF-8 and append it to `out`. This is how we
// turn a decoded \uXXXX escape back into the bytes a std::string holds.
static void append_utf8(std::string& out, unsigned int cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

Lexer::Lexer(std::string_view source) : source_(source) {}

// ---------------------------------------------------------------------------
// Cursor helpers
// ---------------------------------------------------------------------------
bool Lexer::at_end() const { return pos_ >= source_.size(); }

char Lexer::current() const { return at_end() ? '\0' : source_[pos_]; }

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        ++line_;
        column_ = 1;
    } else {
        ++column_;
    }
    return c;
}

void Lexer::skip_whitespace() {
    // JSON whitespace is exactly space, tab, CR and LF — nothing else.
    while (!at_end()) {
        char c = current();
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            advance();
        } else {
            break;
        }
    }
}

void Lexer::error(const std::string& message) const {
    throw ParseError(message, line_, column_);
}

// ---------------------------------------------------------------------------
// peek / next
// ---------------------------------------------------------------------------
const Token& Lexer::peek() {
    if (!has_peeked_) {
        peeked_ = next();
        has_peeked_ = true;
    }
    return peeked_;
}

Token Lexer::next() {
    // Serve a cached peeked token first, if any.
    if (has_peeked_) {
        has_peeked_ = false;
        return std::move(peeked_);
    }

    skip_whitespace();

    // Capture the start position so the token points at its first character,
    // not at wherever the cursor ends up after scanning.
    int start_line = line_;
    int start_col = column_;

    if (at_end()) {
        return Token{TokenType::EndOfInput, "", 0, start_line, start_col};
    }

    char c = current();
    switch (c) {
        case '{': advance(); return {TokenType::LBrace,   "{", 0, start_line, start_col};
        case '}': advance(); return {TokenType::RBrace,   "}", 0, start_line, start_col};
        case '[': advance(); return {TokenType::LBracket, "[", 0, start_line, start_col};
        case ']': advance(); return {TokenType::RBracket, "]", 0, start_line, start_col};
        case ':': advance(); return {TokenType::Colon,    ":", 0, start_line, start_col};
        case ',': advance(); return {TokenType::Comma,    ",", 0, start_line, start_col};
        case '"': return scan_string();
        case 't':
        case 'f':
        case 'n': return scan_keyword();
        default:
            // A number starts with a digit or a leading minus. Everything else
            // is genuinely unexpected input.
            if (c == '-' || (c >= '0' && c <= '9')) {
                return scan_number();
            }
            error(std::string("unexpected character '") + c + "'");
    }
}

// ---------------------------------------------------------------------------
// String scanning
// ---------------------------------------------------------------------------
Token Lexer::scan_string() {
    int start_line = line_;
    int start_col = column_;
    advance(); // consume the opening quote

    std::string value;
    while (true) {
        if (at_end()) {
            error("unterminated string literal");
        }
        char c = current();
        if (c == '"') {
            advance(); // consume closing quote
            break;
        }
        if (c == '\\') {
            advance(); // consume backslash
            scan_escape(value);
            continue;
        }
        // Per RFC 8259, raw control characters (< 0x20) are not allowed inside
        // a string; they must be escaped.
        if (static_cast<unsigned char>(c) < 0x20) {
            error("unescaped control character in string");
        }
        value.push_back(advance());
    }

    return Token{TokenType::String, std::move(value), 0, start_line, start_col};
}

void Lexer::scan_escape(std::string& out) {
    if (at_end()) {
        error("unterminated escape sequence");
    }
    char e = advance();
    switch (e) {
        case '"':  out.push_back('"');  break;
        case '\\': out.push_back('\\'); break;
        case '/':  out.push_back('/');  break;
        case 'b':  out.push_back('\b'); break;
        case 'f':  out.push_back('\f'); break;
        case 'n':  out.push_back('\n'); break;
        case 'r':  out.push_back('\r'); break;
        case 't':  out.push_back('\t'); break;
        case 'u': {
            // Parse exactly four hex digits into a code point.
            auto read_hex4 = [this]() -> unsigned int {
                unsigned int cp = 0;
                for (int i = 0; i < 4; ++i) {
                    if (at_end()) {
                        error("truncated \\u escape");
                    }
                    char h = advance();
                    cp <<= 4;
                    if (h >= '0' && h <= '9')      cp |= static_cast<unsigned>(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
                    else error(std::string("invalid hex digit '") + h + "' in \\u escape");
                }
                return cp;
            };

            unsigned int cp = read_hex4();

            // UTF-16 surrogate handling: a high surrogate (D800–DBFF) must be
            // followed by a \u low surrogate (DC00–DFFF); together they encode a
            // code point above the BMP.
            if (cp >= 0xD800 && cp <= 0xDBFF) {
                if (current() != '\\') {
                    error("expected low surrogate after high surrogate");
                }
                advance(); // backslash
                if (current() != 'u') {
                    error("expected \\u low surrogate after high surrogate");
                }
                advance(); // u
                unsigned int lo = read_hex4();
                if (lo < 0xDC00 || lo > 0xDFFF) {
                    error("invalid low surrogate in \\u escape");
                }
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                error("unexpected low surrogate in \\u escape");
            }
            append_utf8(out, cp);
            break;
        }
        default:
            error(std::string("invalid escape sequence '\\") + e + "'");
    }
}

// ---------------------------------------------------------------------------
// Number scanning
// ---------------------------------------------------------------------------
Token Lexer::scan_number() {
    int start_line = line_;
    int start_col = column_;
    std::size_t start_pos = pos_;

    auto is_digit = [](char c) { return c >= '0' && c <= '9'; };

    // Grammar (RFC 8259):
    //   number = [ '-' ] int [ frac ] [ exp ]
    //   int    = '0' | digit1-9 *digit
    //   frac   = '.' 1*digit
    //   exp    = ('e'|'E') ['+'|'-'] 1*digit
    // We validate the shape by hand so we can produce a precise error, then
    // hand the raw slice to std::from_chars for the actual float conversion.

    if (current() == '-') advance();

    if (current() == '0') {
        advance(); // a leading zero must not be followed by more digits
    } else if (is_digit(current())) {
        while (is_digit(current())) advance();
    } else {
        error("invalid number: expected a digit");
    }

    if (current() == '.') {
        advance();
        if (!is_digit(current())) {
            error("invalid number: expected digit after decimal point");
        }
        while (is_digit(current())) advance();
    }

    if (current() == 'e' || current() == 'E') {
        advance();
        if (current() == '+' || current() == '-') advance();
        if (!is_digit(current())) {
            error("invalid number: expected digit in exponent");
        }
        while (is_digit(current())) advance();
    }

    std::string_view slice = source_.substr(start_pos, pos_ - start_pos);

    // std::from_chars for floating point is the modern, locale-independent,
    // allocation-free way to convert. It never reads past `end`, so it cannot
    // wander into trailing input.
    double value = 0;
    auto result = std::from_chars(slice.data(), slice.data() + slice.size(), value);
    if (result.ec != std::errc()) {
        // The only realistic failure here is overflow to a value the double
        // cannot represent; the grammar check above already rejected junk.
        error("number out of range: " + std::string(slice));
    }

    return Token{TokenType::Number, std::string(slice), value, start_line, start_col};
}

// ---------------------------------------------------------------------------
// Keyword scanning (true / false / null)
// ---------------------------------------------------------------------------
Token Lexer::scan_keyword() {
    int start_line = line_;
    int start_col = column_;

    // Match the whole keyword literally. We check each character rather than
    // reading an identifier and comparing, so a typo like "tru" or "nul" fails
    // with a position at the exact mismatch.
    auto match = [&](std::string_view word, TokenType type) -> Token {
        for (char expected : word) {
            if (current() != expected) {
                error("invalid literal (did you mean '" + std::string(word) + "'?)");
            }
            advance();
        }
        return Token{type, std::string(word), 0, start_line, start_col};
    };

    switch (current()) {
        case 't': return match("true", TokenType::True);
        case 'f': return match("false", TokenType::False);
        case 'n': return match("null", TokenType::Null);
    }
    error("invalid literal");
}

} // namespace myjq
