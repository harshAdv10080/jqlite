//
// json_value.cpp — the handful of JsonValue members that are worth keeping out
// of the header (either because they touch <algorithm>-style logic or to keep
// the header lean).
//
#include "myjq/json_value.hpp"

namespace myjq {

const JsonValue* JsonValue::find(const std::string& key) const {
    // std::get_if returns a pointer to the alternative if the variant currently
    // holds it, or nullptr otherwise — no exception, which is exactly what we
    // want for a "maybe it's an object, maybe not" lookup.
    if (const Object* obj = std::get_if<Object>(&data_)) {
        auto it = obj->find(key);
        if (it != obj->end()) {
            return &it->second;
        }
    }
    return nullptr;
}

const char* JsonValue::type_name() const noexcept {
    // A plain switch over the variant index is clearer here than a std::visit
    // with six lambdas that all just return a string literal.
    switch (type()) {
        case Null:       return "null";
        case Bool:       return "boolean";
        case Number:     return "number";
        case String:     return "string";
        case ArrayType:  return "array";
        case ObjectType: return "object";
    }
    return "unknown"; // unreachable; keeps -Wreturn-type quiet
}

} // namespace myjq
