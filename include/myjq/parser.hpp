#pragma once
//
// parser.hpp — the recursive-descent parser front door.
//
// The grammar is tiny:
//
//   value  -> object | array | string | number | 'true' | 'false' | 'null'
//   object -> '{' ( member ( ',' member )* )? '}'
//   member -> string ':' value
//   array  -> '[' ( value ( ',' value )* )? ']'
//
// Each rule becomes one function in parser.cpp. "Recursive descent" just means
// the functions call each other the same way the grammar rules refer to each
// other: parse_array calls parse_value, which may call parse_array again for a
// nested list. The C++ call stack mirrors the nesting depth of the document.
//
#include <string_view>

#include "myjq/json_value.hpp"

namespace myjq {

// Parse a complete JSON document. Throws ParseError (with line/column) on any
// malformed input, including trailing content after the top-level value.
JsonValue parse(std::string_view input);

} // namespace myjq
