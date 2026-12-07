#!/usr/bin/env bash
#
# mayhem/build.sh — RE-UE4SS fuzz harnesses + self-test.
#
# RE-UE4SS is a Windows-only DLL (MSVC/clang-cl); its top-level CMake needs the private UEPseudo
# submodule (deps/first/Unreal), Win32, Rust and several FetchContent deps, so it cannot configure on
# Linux. The portable, first-party libraries that read untrusted text — ParserBase (tokenizer),
# IniParser (UE4SS-settings.ini and the layout .ini files), JSON, and the header-only Helpers/String —
# are compiled here directly from the same source lists their CMakeLists.txt use, with
# $SANITIZER_FLAGS so the fuzzed code is instrumented. fmt (upstream pins 11.2.0) is used header-only
# from the in-image cache /opt/toolchains/deps/fmt-11.2.0 (no network). Two Linux portability shims,
# force-included, live in mayhem/harnesses/ (see the comments there).
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${FMT_DIR:=/opt/toolchains/deps/fmt-11.2.0}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
D="$SRC/deps/first"
H="$SRC/mayhem/harnesses"
OUT="$SRC/build/mayhem"          # /build is gitignored upstream, so `git clean -ffdX` removes it
mkdir -p "$OUT"

INC=(-I"$D/ParserBase/include" -I"$D/IniParser/include" -I"$D/JSON/include" -I"$D/File/include"
     -I"$D/Helpers/include" -I"$D/String/include" -I"$D/Constructs/include" -I"$FMT_DIR/include")
DEFS=(-DRC_PARSER_BASE_BUILD_STATIC -DRC_FILE_BUILD_STATIC -DRC_HELPERS_BUILD_STATIC
      -DRC_INI_PARSER_BUILD_STATIC -DRC_JSON_BUILD_STATIC -DRC_STRING_BUILD_STATIC -DFMT_HEADER_ONLY)
CXXSTD=(-std=c++23 -include "$H/linux_compat.hpp" -Wno-deprecated-declarations)

PARSERBASE_SRCS=("$D"/ParserBase/src/*.cpp)
INI_SRCS=("$D/IniParser/src/Ini.cpp" "$D/IniParser/src/Value.cpp" "$D/IniParser/src/TokenParser.cpp")  # IniParser/CMakeLists.txt
JSON_SRCS=("$D"/JSON/src/*.cpp "$D"/JSON/src/Parser/Parser.cpp)
JSON_TOKENPARSER="$D/JSON/src/Parser/TokenParser.cpp"

# compile <objdir> <flags...> -- <sources...> : one object per source, in parallel
compile() {
  local dir="$1"; shift
  local flags=()
  while [ "$1" != "--" ]; do flags+=("$1"); shift; done; shift
  mkdir -p "$dir"
  local pids=() src obj extra
  for src in "$@"; do
    obj="$dir/$(echo "${src#$SRC/}" | tr '/' '_').o"
    extra=()
    [ "$src" = "$JSON_TOKENPARSER" ] && extra=(-include "$H/json_stoll_shim.hpp")
    "$CXX" "${flags[@]}" "${extra[@]}" -c "$src" -o "$obj" &
    pids+=($!)
    if [ "${#pids[@]}" -ge "$MAYHEM_JOBS" ]; then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
  done
  for p in "${pids[@]}"; do wait "$p"; done
}

ALL_SRCS=("${PARSERBASE_SRCS[@]}" "${INI_SRCS[@]}" "${JSON_SRCS[@]}" "$JSON_TOKENPARSER" "$H/linuxfile_stub.cpp")

# 1) The project libraries, sanitized + DWARF 3 + SanCov (fuzz build). -fsanitize=fuzzer-no-link is
#    unconditional: $SANITIZER_FLAGS carries no coverage instrumentation, and without it the library
#    code records no edges.
FZ="$OUT/fuzz"
COV=-fsanitize=fuzzer-no-link
# shellcheck disable=SC2086
compile "$FZ" -O1 $SANITIZER_FLAGS $COV $DEBUG_FLAGS "${CXXSTD[@]}" "${INC[@]}" "${DEFS[@]}" -- "${ALL_SRCS[@]}" \
  "$H/fuzz_ini.cpp" "$H/fuzz_json.cpp" "$H/fuzz_string.cpp"
obj() { echo "$1/$(echo "${2#$SRC/}" | tr '/' '_').o"; }
PB_OBJS=(); for s in "${PARSERBASE_SRCS[@]}"; do PB_OBJS+=("$(obj "$FZ" "$s")"); done
INI_OBJS=(); for s in "${INI_SRCS[@]}"; do INI_OBJS+=("$(obj "$FZ" "$s")"); done
JSON_OBJS=(); for s in "${JSON_SRCS[@]}" "$JSON_TOKENPARSER"; do JSON_OBJS+=("$(obj "$FZ" "$s")"); done
STUB_OBJ="$(obj "$FZ" "$H/linuxfile_stub.cpp")"

# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

link() {  # link <name> <objs...>
  local name="$1"; shift
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$@" "$OUT/lsan_off.o" -o "$SRC/$name"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $COV $DEBUG_FLAGS "$@" "$OUT/lsan_off.o" "$OUT/standalone_main.o" -o "$SRC/$name-standalone"
}
link fuzz_ini    "$(obj "$FZ" "$H/fuzz_ini.cpp")"    "${INI_OBJS[@]}"  "${PB_OBJS[@]}" "$STUB_OBJ"
link fuzz_json   "$(obj "$FZ" "$H/fuzz_json.cpp")"   "${JSON_OBJS[@]}" "${PB_OBJS[@]}" "$STUB_OBJ"
link fuzz_string "$(obj "$FZ" "$H/fuzz_string.cpp")"

# 2) Self-test (functional oracle) with NORMAL flags, independent of the fuzz build.
#    Upstream ships no tests for these libraries; mayhem/selftest/selftest.cpp holds known-answer
#    tests over their public API.
TS="$OUT/test"
# shellcheck disable=SC2086
compile "$TS" -O2 $COVERAGE_FLAGS "${CXXSTD[@]}" "${INC[@]}" "${DEFS[@]}" -- "${ALL_SRCS[@]}" "$SRC/mayhem/selftest/selftest.cpp"
TS_OBJS=(); for s in "${ALL_SRCS[@]}" "$SRC/mayhem/selftest/selftest.cpp"; do TS_OBJS+=("$(obj "$TS" "$s")"); done
# shellcheck disable=SC2086
$CXX $COVERAGE_FLAGS "${TS_OBJS[@]}" -o "$SRC/ue4ss_selftest"

ls -l "$SRC"/fuzz_ini "$SRC"/fuzz_json "$SRC"/fuzz_string "$SRC"/ue4ss_selftest
