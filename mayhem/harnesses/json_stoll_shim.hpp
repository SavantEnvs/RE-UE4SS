// Force-included ONLY into deps/first/JSON/src/Parser/TokenParser.cpp.
// TokenParser.cpp does `std::make_unique<JSON::Number>(std::stoll(...))`. On Windows int64_t is
// `long long`, so that picks Number(int64_t). On Linux (LP64) int64_t is `long`, and a `long long`
// argument is ambiguous between Number's int64_t/int32_t/uint64_t/... constructors, so the file does not
// compile. Route that one call through a function returning int64_t; it calls std::stoll unchanged, so
// parsing behavior (including the exceptions std::stoll throws) is exactly upstream's.
#pragma once
#include "linux_compat.hpp"
#include <cstdint>
#include <string>
namespace rc_mayhem_compat {
inline std::int64_t stoll_i64(const std::string& s, std::size_t* pos = nullptr, int base = 10) { return std::stoll(s, pos, base); }
inline std::int64_t stoll_i64(const std::wstring& s, std::size_t* pos = nullptr, int base = 10) { return std::stoll(s, pos, base); }
}
namespace std { using ::rc_mayhem_compat::stoll_i64; }
#define stoll stoll_i64
