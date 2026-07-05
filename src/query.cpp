//
// query.cpp — compiling and evaluating the path query language.
//
#include "myjq/query.hpp"

#include "myjq/error.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <string>

namespace myjq {
namespace {

bool is_ident_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
bool is_ident_char(char c) {
    return is_ident_start(c) || (c >= '0' && c <= '9');
}

// A tiny hand-written scanner over the query text. It shares the same spirit as
// the JSON lexer (a cursor plus small consume helpers) but the language is
// simple enough that compilation and scanning live together here.
class Compiler {
public:
    explicit Compiler(std::string_view text) : text_(text) {}

    std::vector<QueryStep> compile() {
        // Pipe-separated segments: `.a.b | length`. Each segment is either the
        // `length` builtin or a path, and every segment must be non-empty — so a
        // dangling `|` or an empty query string is a syntax error, caught when
        // the next loop iteration tries (and fails) to consume a segment.
        while (true) {
            skip_spaces();
            if (match_keyword("length")) {
                steps_.push_back({QueryStep::Kind::Length, "", 0});
            } else {
                compile_path_segment();
            }
            skip_spaces();
            if (pos_ >= text_.size()) {
                break;
            }
            if (text_[pos_] == '|') {
                ++pos_;
                continue;   // loop around; the next segment is now required
            }
            fail("unexpected character in query: '" + std::string(1, text_[pos_]) + "'");
        }
        return std::move(steps_);
    }

private:
    void compile_path_segment() {
        // A path is a run of steps: leading '.' is allowed and a lone '.' means
        // identity (no steps). We loop consuming .field / [..] / .[] / [] until
        // we hit a '|' or the end.
        bool consumed_anything = false;
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t') break;   // whitespace ends a segment
            if (c == '|') break;

            if (c == '.') {
                ++pos_;
                consumed_anything = true;
                if (pos_ < text_.size() && text_[pos_] == '[') {
                    // ".[" — let the bracket branch handle it on the next loop.
                    continue;
                }
                if (pos_ < text_.size() && is_ident_start(text_[pos_])) {
                    steps_.push_back({QueryStep::Kind::Field, read_identifier(), 0});
                    continue;
                }
                // A trailing '.' (identity) is only valid at a segment boundary.
                if (pos_ >= text_.size() || text_[pos_] == '|' || text_[pos_] == ' ') {
                    continue; // identity: contributes no step
                }
                fail("expected field name after '.'");
            } else if (c == '[') {
                ++pos_;
                consumed_anything = true;
                if (pos_ < text_.size() && text_[pos_] == ']') {
                    ++pos_;
                    steps_.push_back({QueryStep::Kind::Iterate, "", 0});
                } else {
                    long index = read_integer();
                    expect(']');
                    steps_.push_back({QueryStep::Kind::Index, "", index});
                }
            } else {
                if (!consumed_anything) {
                    fail("query must start with '.', '[', or 'length'");
                }
                break;
            }
        }
        if (!consumed_anything) {
            fail("empty query segment");
        }
    }

    std::string read_identifier() {
        std::size_t start = pos_;
        while (pos_ < text_.size() && is_ident_char(text_[pos_])) ++pos_;
        return std::string(text_.substr(start, pos_ - start));
    }

    long read_integer() {
        std::size_t start = pos_;
        if (pos_ < text_.size() && text_[pos_] == '-') ++pos_;
        std::size_t digits_start = pos_;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        if (pos_ == digits_start) {
            fail("expected an integer index inside '[...]'");
        }
        std::string digits(text_.substr(start, pos_ - start));
        try {
            return std::stol(digits);
        } catch (const std::exception&) {
            // std::stol throws std::out_of_range for indices that overflow long;
            // surface it as a QueryError like every other query problem rather
            // than letting it escape uncaught.
            fail("index '" + digits + "' is out of range");
        }
    }

    bool match_keyword(std::string_view word) {
        // Match only if the whole word is present and not followed by an
        // identifier char (so "lengthy" is not read as "length").
        if (text_.substr(pos_, word.size()) != word) return false;
        std::size_t after = pos_ + word.size();
        if (after < text_.size() && is_ident_char(text_[after])) return false;
        pos_ = after;
        return true;
    }

    void expect(char c) {
        if (pos_ >= text_.size() || text_[pos_] != c) {
            fail(std::string("expected '") + c + "'");
        }
        ++pos_;
    }

    void skip_spaces() {
        while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\t')) ++pos_;
    }

    [[noreturn]] void fail(const std::string& message) {
        throw QueryError("query error at position " + std::to_string(pos_) + ": " + message);
    }

    std::string_view       text_;
    std::size_t            pos_ = 0;
    std::vector<QueryStep> steps_;
};

// Compute the length builtin for a single value, per the documented rules.
JsonValue value_length(const JsonValue& v) {
    switch (v.type()) {
        case JsonValue::Null:       return JsonValue(0);
        case JsonValue::ArrayType:  return JsonValue(static_cast<double>(v.as_array().size()));
        case JsonValue::ObjectType: return JsonValue(static_cast<double>(v.as_object().size()));
        case JsonValue::String: {
            // Count Unicode code points, not bytes, so "length" of a multi-byte
            // string matches what a user sees. Continuation bytes (10xxxxxx)
            // are skipped.
            std::size_t count = 0;
            for (unsigned char c : v.as_string()) {
                if ((c & 0xC0) != 0x80) ++count;
            }
            return JsonValue(static_cast<double>(count));
        }
        case JsonValue::Number:     return JsonValue(std::abs(v.as_number()));
        case JsonValue::Bool:
            throw QueryError("length: boolean has no length");
    }
    throw QueryError("length: unsupported type");
}

// Apply one step to one input value, appending zero or more results to `out`.
void apply_step(const QueryStep& step, const JsonValue& in, std::vector<JsonValue>& out) {
    switch (step.kind) {
        case QueryStep::Kind::Field: {
            if (!in.is_object()) {
                throw QueryError("cannot index " + std::string(in.type_name()) +
                                 " with field \"" + step.field + "\"");
            }
            const JsonValue* found = in.find(step.field);
            if (!found) {
                throw QueryError("object has no field \"" + step.field + "\"");
            }
            out.push_back(*found);
            break;
        }
        case QueryStep::Kind::Index: {
            if (!in.is_array()) {
                throw QueryError("cannot index " + std::string(in.type_name()) +
                                 " with a number");
            }
            const auto& arr = in.as_array();
            // Negative indices count from the end, jq-style.
            long idx = step.index;
            if (idx < 0) idx += static_cast<long>(arr.size());
            if (idx < 0 || idx >= static_cast<long>(arr.size())) {
                throw QueryError("array index " + std::to_string(step.index) +
                                 " out of range (size " + std::to_string(arr.size()) + ")");
            }
            out.push_back(arr[static_cast<std::size_t>(idx)]);
            break;
        }
        case QueryStep::Kind::Iterate: {
            if (in.is_array()) {
                for (const auto& e : in.as_array()) out.push_back(e);
            } else if (in.is_object()) {
                for (const auto& [key, value] : in.as_object()) {
                    (void)key;
                    out.push_back(value);
                }
            } else {
                throw QueryError("cannot iterate over " + std::string(in.type_name()));
            }
            break;
        }
        case QueryStep::Kind::Length:
            out.push_back(value_length(in));
            break;
    }
}

} // namespace

Query Query::compile(std::string_view text) {
    Query q;
    q.steps_ = Compiler(text).compile();
    return q;
}

std::vector<JsonValue> Query::evaluate(const JsonValue& root) const {
    // The stream starts as a single value: the whole document. Each step maps
    // the current stream to the next one — most steps are 1->1, but Iterate is
    // 1->many, which is why we carry a vector rather than a single optional.
    std::vector<JsonValue> current;
    current.push_back(root);

    for (const QueryStep& step : steps_) {
        std::vector<JsonValue> next;
        next.reserve(current.size());
        for (const JsonValue& value : current) {
            apply_step(step, value, next);
        }
        current = std::move(next);
    }
    return current;
}

} // namespace myjq
