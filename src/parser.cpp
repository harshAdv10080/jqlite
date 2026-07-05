//
// parser.cpp — recursive-descent parser turning a token stream into a
// JsonValue tree.
//
#include "myjq/parser.hpp"

#include "myjq/error.hpp"
#include "myjq/lexer.hpp"

#include <string>
#include <utility>

namespace myjq {
namespace {

// A small stateful helper so the grammar functions can share the lexer and a
// couple of utilities without passing them around explicitly. It lives entirely
// inside this translation unit — the public surface is just parse().
class Parser {
public:
    explicit Parser(std::string_view input) : lexer_(input) {}

    JsonValue parse_document() {
        JsonValue value = parse_value();
        // A well-formed document has exactly one top-level value. Anything left
        // over (e.g. "1 2" or "{} garbage") is an error — this is what catches
        // trailing junk that a naive parser would silently ignore.
        const Token& tok = lexer_.peek();
        if (tok.type != TokenType::EndOfInput) {
            fail(tok, "unexpected trailing content after JSON value");
        }
        return value;
    }

private:
    // value -> object | array | string | number | true | false | null
    JsonValue parse_value() {
        const Token& tok = lexer_.peek();
        switch (tok.type) {
            case TokenType::LBrace:   return parse_object();
            case TokenType::LBracket: return parse_array();
            case TokenType::String:   return JsonValue(lexer_.next().text);
            case TokenType::Number:   return JsonValue(lexer_.next().number);
            case TokenType::True:     lexer_.next(); return JsonValue(true);
            case TokenType::False:    lexer_.next(); return JsonValue(false);
            case TokenType::Null:     lexer_.next(); return JsonValue(nullptr);
            default:
                // Empty input, a stray ']', a bare ',', etc. all land here.
                fail(tok, "expected a JSON value");
        }
    }

    // object -> '{' ( string ':' value ( ',' string ':' value )* )? '}'
    JsonValue parse_object() {
        expect(TokenType::LBrace);
        JsonValue::Object object;

        // Handle the empty object as a special case so the comma loop below can
        // assume every iteration begins with a real member.
        if (lexer_.peek().type == TokenType::RBrace) {
            lexer_.next();
            return JsonValue(std::move(object));
        }

        while (true) {
            // A member key must be a string — this is where {1: 2} is rejected.
            Token key = expect(TokenType::String, "expected string key in object");
            expect(TokenType::Colon, "expected ':' after object key");
            JsonValue value = parse_value();
            object.insert_or_assign(std::move(key.text), std::move(value));

            const Token& sep = lexer_.peek();
            if (sep.type == TokenType::Comma) {
                lexer_.next();
                // Reject a trailing comma: after a comma we must see another
                // key, never a closing brace.
                if (lexer_.peek().type == TokenType::RBrace) {
                    fail(lexer_.peek(), "trailing comma before '}'");
                }
                continue;
            }
            if (sep.type == TokenType::RBrace) {
                lexer_.next();
                break;
            }
            fail(sep, "expected ',' or '}' in object");
        }
        return JsonValue(std::move(object));
    }

    // array -> '[' ( value ( ',' value )* )? ']'
    JsonValue parse_array() {
        expect(TokenType::LBracket);
        JsonValue::Array array;

        if (lexer_.peek().type == TokenType::RBracket) {
            lexer_.next();
            return JsonValue(std::move(array));
        }

        while (true) {
            array.push_back(parse_value());

            const Token& sep = lexer_.peek();
            if (sep.type == TokenType::Comma) {
                lexer_.next();
                if (lexer_.peek().type == TokenType::RBracket) {
                    fail(lexer_.peek(), "trailing comma before ']'");
                }
                continue;
            }
            if (sep.type == TokenType::RBracket) {
                lexer_.next();
                break;
            }
            fail(sep, "expected ',' or ']' in array");
        }
        return JsonValue(std::move(array));
    }

    // --- helpers -----------------------------------------------------------

    // Consume the next token, asserting it is of the expected type. Returns the
    // consumed token so callers can read its text (used for object keys).
    Token expect(TokenType type, const char* what = nullptr) {
        const Token& tok = lexer_.peek();
        if (tok.type != type) {
            std::string msg = what
                ? std::string(what)
                : std::string("expected ") + token_type_name(type);
            fail(tok, msg);
        }
        return lexer_.next();
    }

    // Build a rich error message that names both what we got and where.
    [[noreturn]] void fail(const Token& tok, const std::string& message) {
        std::string full = message + ", found " + token_type_name(tok.type);
        throw ParseError(full, tok.line, tok.column);
    }

    Lexer lexer_;
};

} // namespace

JsonValue parse(std::string_view input) {
    // Skip an optional leading UTF-8 byte-order mark (EF BB BF). It is not part
    // of the JSON grammar, but many editors and tools on Windows (Notepad,
    // PowerShell's `Set-Content -Encoding utf8`, etc.) prepend one, and RFC 8259
    // permits implementations to ignore it. Stripping it here means a BOM never
    // surfaces as a baffling "unexpected character" at line 1, col 1.
    if (input.size() >= 3 &&
        static_cast<unsigned char>(input[0]) == 0xEF &&
        static_cast<unsigned char>(input[1]) == 0xBB &&
        static_cast<unsigned char>(input[2]) == 0xBF) {
        input.remove_prefix(3);
    }

    Parser parser(input);
    return parser.parse_document();
}

} // namespace myjq
