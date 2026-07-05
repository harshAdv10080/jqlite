#pragma once
//
// json_value.hpp — the in-memory representation of a parsed JSON document.
//
// A JSON document is a recursive tree: arrays and objects contain more JSON
// values, which may themselves be arrays and objects. We model the "a value is
// exactly one of six things" nature of JSON with a std::variant, which is a
// type-safe tagged union. The variant *is* the tag: there is no separate enum
// to keep in sync, and it is impossible to read the value as the wrong type
// without either checking first (std::holds_alternative / get_if) or getting a
// std::bad_variant_access exception.
//
#include <cstddef>   // std::nullptr_t
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace myjq {

class JsonValue {
public:
    // The container aliases refer back to JsonValue, so the type is recursive.
    // std::vector officially supports an incomplete value type (C++17
    // [vector.overview]); std::map is not formally required to, but every major
    // standard library (libstdc++, libc++, MSVC STL) supports it, and the task
    // explicitly asks for std::map — so we use it deliberately.
    using Array   = std::vector<JsonValue>;
    using Object  = std::map<std::string, JsonValue>;

    // The order of alternatives matters only for index() below; we keep it in
    // the same order the task specified.
    using Variant = std::variant<std::nullptr_t, // null
                                 bool,            // true / false
                                 double,          // all numbers (JSON has one
                                                  // numeric type)
                                 std::string,     // decoded string value
                                 Array,           // [ ... ]
                                 Object>;         // { ... }

    // Names for the variant indices, used by type_name() and for readable
    // holds_alternative checks. Keep in lock-step with Variant above.
    enum Type { Null = 0, Bool, Number, String, ArrayType, ObjectType };

    // --- Constructors -------------------------------------------------------
    // Implicit construction from the underlying C++ types makes building test
    // fixtures and literals ergonomic: JsonValue v = 3.0;  or  {"a", true}.
    JsonValue() : data_(nullptr) {}
    JsonValue(std::nullptr_t) : data_(nullptr) {}
    JsonValue(bool b) : data_(b) {}
    JsonValue(double d) : data_(d) {}
    JsonValue(int i) : data_(static_cast<double>(i)) {}   // JSON has no ints
    JsonValue(const char* s) : data_(std::string(s)) {}
    JsonValue(std::string s) : data_(std::move(s)) {}
    JsonValue(Array a) : data_(std::move(a)) {}
    JsonValue(Object o) : data_(std::move(o)) {}

    // --- Raw access to the variant -----------------------------------------
    const Variant& data() const noexcept { return data_; }
    Variant&       data() noexcept { return data_; }
    Type type() const noexcept { return static_cast<Type>(data_.index()); }

    // --- Type predicates ----------------------------------------------------
    bool is_null()   const noexcept { return type() == Null; }
    bool is_bool()   const noexcept { return type() == Bool; }
    bool is_number() const noexcept { return type() == Number; }
    bool is_string() const noexcept { return type() == String; }
    bool is_array()  const noexcept { return type() == ArrayType; }
    bool is_object() const noexcept { return type() == ObjectType; }

    // --- Typed accessors ----------------------------------------------------
    // These std::get calls throw std::bad_variant_access if the value is not of
    // the requested type. Callers that are unsure should check with the
    // predicates first, or use find() for object lookups.
    bool               as_bool()   const { return std::get<bool>(data_); }
    double             as_number() const { return std::get<double>(data_); }
    const std::string& as_string() const { return std::get<std::string>(data_); }
    const Array&       as_array()  const { return std::get<Array>(data_); }
    const Object&      as_object() const { return std::get<Object>(data_); }
    Array&             as_array()  { return std::get<Array>(data_); }
    Object&            as_object() { return std::get<Object>(data_); }

    // Safe object lookup: returns nullptr when this value is not an object or
    // the key is absent. Lets callers avoid a throw for the common "does this
    // field exist?" question.
    const JsonValue* find(const std::string& key) const;

    // Human-readable type name for error messages ("object", "array", ...).
    const char* type_name() const noexcept;

    // Structural equality — used heavily by the tests. std::variant already
    // gives us the correct member-wise comparison for free.
    bool operator==(const JsonValue& other) const { return data_ == other.data_; }
    bool operator!=(const JsonValue& other) const { return !(*this == other); }

private:
    Variant data_;
};

} // namespace myjq
