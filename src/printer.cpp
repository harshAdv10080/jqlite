//
// printer.cpp — JsonValue -> JSON text.
//
#include "myjq/printer.hpp"

#include <array>
#include <charconv>   // std::to_chars
#include <cmath>      // std::isfinite, std::floor
#include <cstdio>
#include <string>
#include <variant>

namespace myjq {

std::string escape_json_string(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 2);
    out.push_back('"');
    for (unsigned char c : raw) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    // Other control characters must be emitted as \u00XX. Any
                    // byte >= 0x20 (including UTF-8 continuation bytes) is passed
                    // through verbatim, so valid UTF-8 survives the round-trip.
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

// Format a JSON number. JSON has a single numeric type, which we store as a
// double, so we have to make a presentation choice: integral values print
// without a decimal point ("42", not "42.0"), everything else uses the shortest
// representation that round-trips exactly (std::to_chars gives us that).
static std::string format_number(double value) {
    // Non-finite values cannot be represented in JSON. We never *produce* them
    // from parsing (the grammar has no inf/nan), but a value built in code could
    // hold one, so we degrade to null rather than emit invalid JSON.
    if (!std::isfinite(value)) {
        return "null";
    }

    // Integral and within the range where a double represents every integer
    // exactly (|x| < 2^53): print as an integer.
    if (std::floor(value) == value && std::abs(value) < 9007199254740992.0) {
        long long as_int = static_cast<long long>(value);
        return std::to_string(as_int);
    }

    // Otherwise let std::to_chars pick the shortest round-tripping form.
    std::array<char, 32> buf;
    auto result = std::to_chars(buf.data(), buf.data() + buf.size(), value);
    return std::string(buf.data(), result.ptr);
}

namespace {

// The recursive worker. Carries the current indent depth and options.
struct Writer {
    const PrintOptions& opts;
    std::string out;

    void indent(int depth) {
        if (opts.pretty) {
            out.append(static_cast<std::size_t>(depth) * opts.indent, ' ');
        }
    }
    void newline() {
        if (opts.pretty) out.push_back('\n');
    }

    void write(const JsonValue& value, int depth) {
        // std::visit dispatches on whichever alternative the variant currently
        // holds, calling the matching lambda. This is the type-safe replacement
        // for a switch-on-a-tag: add a new alternative and the code stops
        // compiling until you handle it.
        std::visit([&](const auto& v) { write_alt(v, depth); }, value.data());
    }

    // One overload per alternative type. Overload resolution picks the right one
    // for the concrete type std::visit hands us.
    void write_alt(std::nullptr_t, int) { out += "null"; }
    void write_alt(bool b, int) { out += b ? "true" : "false"; }
    void write_alt(double d, int) { out += format_number(d); }
    void write_alt(const std::string& s, int) { out += escape_json_string(s); }

    void write_alt(const JsonValue::Array& arr, int depth) {
        if (arr.empty()) { out += "[]"; return; }
        out.push_back('[');
        newline();
        for (std::size_t i = 0; i < arr.size(); ++i) {
            indent(depth + 1);
            write(arr[i], depth + 1);
            if (i + 1 < arr.size()) out.push_back(',');
            newline();
        }
        indent(depth);
        out.push_back(']');
    }

    void write_alt(const JsonValue::Object& obj, int depth) {
        if (obj.empty()) { out += "{}"; return; }
        out.push_back('{');
        newline();
        std::size_t i = 0;
        for (const auto& [key, value] : obj) {
            indent(depth + 1);
            out += escape_json_string(key);
            out += opts.pretty ? ": " : ":";
            write(value, depth + 1);
            if (++i < obj.size()) out.push_back(',');
            newline();
        }
        indent(depth);
        out.push_back('}');
    }
};

} // namespace

std::string to_json(const JsonValue& value, const PrintOptions& options) {
    Writer writer{options, {}};
    writer.write(value, 0);
    return std::move(writer.out);
}

} // namespace myjq
