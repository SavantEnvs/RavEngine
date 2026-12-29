#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# Everything here is a standalone harness over RavEngine's vendored parsers (deps/): the engine itself
# needs a GPU/window/PhysX and is not built. The vendored code is compiled with the sanitizers.
# fuzzer-no-link: SanCov-instrument every vendored library TU too (not only the harness), so Mayhem sees edges in the fuzzed code.
FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
OBJ="$SRC/build/mayhem-obj"
mkdir -p "$OBJ"

# lsan_off hook (docs/rules/c.md): leaks are off by default, ASan/UBSan stay on.
$CXX $FLAGS -c mayhem/lsan_off.cc -o "$OBJ/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"

# 1) The vendored libraries that are fuzzed.
# stb_image does signed left shifts that UBSan flags (benign); only `shift` is relaxed, and only here.
$CC  $FLAGS -fno-sanitize=shift -O1 -c deps/stbi/stb_image.c -Ideps/stbi -o "$OBJ/stb_image.o"
$CC  $FLAGS -O1 -c deps/tinyexr/deps/miniz/miniz.c -o "$OBJ/miniz.o"
$CXX $FLAGS -O1 -std=c++17 -c deps/tinyexr/tinyexr.cc -Ideps/tinyexr -Ideps/tinyexr/deps/miniz -o "$OBJ/tinyexr.o"
$CXX $FLAGS -O1 -std=c++17 -c deps/simdjson/src/simdjson.cpp -Ideps/simdjson/include -Ideps/simdjson/src -o "$OBJ/simdjson.o"

# PhysicsFS (every archiver; the platform files are #if-guarded, so only the Unix/POSIX ones compile in).
mkdir -p "$OBJ/physfs"
for c in deps/physfs/src/*.c; do
  $CC $FLAGS -O1 -c "$c" -o "$OBJ/physfs/$(basename "$c" .c).o"
done

# RmlUi core (static; the harness supplies a stub font engine). `vptr` is relaxed for this library only:
# Element::SetOwnerDocument calls a method through the half-destroyed ElementDocument on every document
# unload (benign in practice, but it would halt every input); ASan and the other UBSan checks stay on.
cmake -S deps/RmlUi -B build/rmlui -G Ninja -DCMAKE_BUILD_TYPE=None \
  -DCMAKE_C_FLAGS="$FLAGS -fno-sanitize=vptr" -DCMAKE_CXX_FLAGS="$FLAGS -fno-sanitize=vptr -O1" \
  -DBUILD_SHARED_LIBS=OFF -DRMLUI_FONT_ENGINE=none -DRMLUI_SAMPLES=OFF -DBUILD_TESTING=OFF \
  -DRMLUI_PRECOMPILED_HEADERS=OFF -DRMLUI_WARNINGS_AS_ERRORS=OFF
cmake --build build/rmlui -j"$MAYHEM_JOBS"
RMLLIB=$(find build/rmlui -name 'librmlui.a' | head -1); [ -n "$RMLLIB" ] || { echo 'librmlui.a not found' >&2; exit 1; }; RMLLIB=$SRC/$RMLLIB

# 2) Harnesses: each linked once with libFuzzer and once with the run-once driver.
build_h() {  # build_h <name> <include flags...>; objects/libs to link come in $LIBS (they must follow the source)
  local name="$1"; shift
  $CXX $FLAGS -O1 -std=c++20 "$@" mayhem/harnesses/$name.cpp $LIBS "$OBJ/lsan_off.o" $LIB_FUZZING_ENGINE -o "$SRC/$name"
  $CXX $FLAGS -O1 -std=c++20 "$@" mayhem/harnesses/$name.cpp $LIBS "$OBJ/lsan_off.o" "$OBJ/standalone_main.o" -o "$SRC/$name-standalone"
}
LIBS=""                                                   build_h fuzz_dds      -Ideps/dds_image/include
LIBS="$OBJ/stb_image.o"                                   build_h fuzz_stbi     -Ideps/stbi
LIBS="$OBJ/tinyexr.o $OBJ/miniz.o"                        build_h fuzz_exr      -Ideps/tinyexr -Ideps/tinyexr/deps/miniz
LIBS="$OBJ/simdjson.o"                                    build_h fuzz_simdjson -Ideps/simdjson/include
LIBS="$RMLLIB"                                            build_h fuzz_rmlui    -Ideps/RmlUi/Include
LIBS="$(echo "$OBJ"/physfs/*.o) -lpthread"                build_h fuzz_physfs   -Ideps/physfs/src
# RavEngine's own binary asset loaders (.rvem/.rves/.rvea): the parsing functions copied verbatim into
# mayhem/harnesses/rve_parsers.hpp (the real .cpp files need GetApp()/GPU). The skeleton and animation formats
# read u16/float fields at odd offsets after variable-length names (benign on x86, hit by every valid file),
# so only the `alignment` UBSan check is relaxed for those two; bounds/overflow/ASan checks stay on.
LIBS=""  build_h fuzz_rvem    -Ideps/glm
LIBS=""  build_h fuzz_rveskel -Ideps/glm -fno-sanitize=alignment
LIBS=""  build_h fuzz_rveanim -Ideps/glm -fno-sanitize=alignment

# 3) The known-answer self test, with the project's NORMAL flags (no sanitizers).
mkdir -p build/selftest
cd build/selftest
clang -O1 -c "$SRC/deps/stbi/stb_image.c" -I"$SRC/deps/stbi" -o stb.o
clang -O1 -c "$SRC/deps/tinyexr/deps/miniz/miniz.c" -o miniz.o
clang++ -O1 -std=c++17 -c "$SRC/deps/tinyexr/tinyexr.cc" -I"$SRC/deps/tinyexr" -I"$SRC/deps/tinyexr/deps/miniz" -o tinyexr.o
clang++ -O1 -std=c++17 -c "$SRC/deps/simdjson/src/simdjson.cpp" -I"$SRC/deps/simdjson/include" -I"$SRC/deps/simdjson/src" -o simdjson.o
clang++ -O1 -std=c++20 "$SRC/mayhem/selftest.cpp" -I"$SRC/deps/dds_image/include" -I"$SRC/deps/stbi" \
  -I"$SRC/deps/tinyexr" -I"$SRC/deps/simdjson/include" -I"$SRC/deps/glm" -I"$SRC/mayhem" -DMAYHEM_DIR="\"$SRC/mayhem\"" stb.o miniz.o tinyexr.o simdjson.o -o "$SRC/build/selftest/selftest"
