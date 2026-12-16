#!/usr/bin/env bash
#
# mayhem/build.sh — build island's fuzz harnesses and the KAT oracle probe.
#
# island has no library target (each app's CMake pulls in Vulkan/glfw/shaderc), so the CPU-only
# modules the harnesses exercise are compiled directly, in island's static plugin mode
# (PLUGINS_DYNAMIC undefined), the same way an app's CMake does with PLUGINS_DYNAMIC off.
# The git submodules those modules need (glm, jsmn, earcut.hpp, libtess2) are not part of the
# checkout; the Dockerfile caches them at pinned commits under /opt/toolchains/deps, and this
# script points a gitignored shadow include tree (build/fuzz/inc) at them. Offline + re-runnable.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${ISLAND_DEPS:=/opt/toolchains/deps}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
M=modules
GLM=$ISLAND_DEPS/glm-2d4c4b4d/src
JSMN=$ISLAND_DEPS/jsmn-053d3cd2/src
EARCUT=$ISLAND_DEPS/earcut-ee3637f5/src
TESS=$ISLAND_DEPS/libtess2-fc525164/src
for d in "$GLM" "$JSMN" "$EARCUT" "$TESS"; do
  [ -d "$d" ] || { echo "missing cached dependency: $d" >&2; exit 1; }
done

# Shadow include tree for the submodule paths upstream sources include ("3rdparty/src/glm/glm/...",
# "3rdparty/jsmn/jsmn.h", "./3rdparty/earcut.hpp/include/..."). build/ is gitignored upstream.
INC=build/fuzz/inc
mkdir -p "$INC/3rdparty/src"
ln -sfn "$GLM" "$INC/3rdparty/src/glm"
ln -sfn "$JSMN" "$INC/3rdparty/jsmn"
ln -sfn "$EARCUT" "$INC/3rdparty/earcut.hpp"

DEFS="-DGLM_ENABLE_EXPERIMENTAL -DGLM_FORCE_DEPTH_ZERO_TO_ONE -DGLM_FORCE_RIGHT_HANDED"
INCS="-I. -I$INC -I$INC/3rdparty/src/glm -I3rdparty/src -I$TESS/Include \
  -I$M/le_core -I$M/le_log -I$M/le_file_watcher -I$M/le_path -I$M/le_2d -I$M/le_parameter_store \
  -I$M/le_tessellator -I$M/le_font -I$M/le_pixels -I$M/le_renderer -I$M/le_bspline -Imayhem/harnesses"

CORE_SRCS="$M/le_core/le_core.cpp $M/le_core/le_api_loader_linux.cpp \
  $M/le_file_watcher/le_file_watcher_linux.cpp $M/le_log/le_log.cpp 3rdparty/src/spooky/SpookyV2.cpp"
MODULE_SRCS="$M/le_path/le_path.cpp $M/le_2d/le_2d_encoder.cpp \
  $M/le_parameter_store/le_parameter_store.cpp $M/le_tessellator/le_tessellator.cpp \
  $M/le_font/le_font.cpp $M/le_font/3rdparty/stb_truetype.cpp \
  $M/le_pixels/le_pixels.cpp $M/le_pixels/3rdparty/stb_image_implementation.cpp \
  $M/le_bspline/le_bspline.cpp"
TESS_SRCS="$(ls "$TESS"/Source/*.c)"

# compile <objdir> <cflags> <cxxflags> <sources...> — one object per source, in parallel.
compile() {
  local out="$1" cflags="$2" cxxflags="$3"; shift 3
  mkdir -p "$out"
  printf '%s\n' "$@" | xargs -P "$MAYHEM_JOBS" -I{} bash -c '
    s="{}"; o="'"$out"'/$(echo "$s" | sed "s|^/||; s|/|_|g").o"
    x=""
    case "$s" in
      # le_log raises SIGINT after every error message unless NDEBUG (a debugger breakpoint aid);
      # that would stop libFuzzer on the first logged error. Logging only, not fuzzed code.
      */le_log/le_log.cpp) x="-DNDEBUG" ;;
      # memcpy(dst, vector.data() == nullptr, 0) on empty outlines / vertex sets (le_path.cpp:1667,
      # le_tessellator.cpp:98): formally UB, benign, and hit by nearly every input (any empty
      # contour), which would hide everything else. Only this one UBSan check is relaxed.
      */le_path/le_path.cpp|*/le_tessellator/le_tessellator.cpp) x="-fno-sanitize=nonnull-attribute" ;;
      # libtess2 calls its comparators through a generic function-pointer type (dict.c:77), a C
      # idiom the -fsanitize=function check rejects on every tessellation.
      */libtess2-*/Source/*.c) x="-fno-sanitize=function" ;;
    esac
    case "$s" in
      *.c) $CC '"$cflags"' $x -c "$s" -o "$o" ;;
      *)   $CXX -std=c++20 '"$cxxflags"' $x -c "$s" -o "$o" ;;
    esac'
}
obj() { echo "$1/$(echo "$2" | sed 's|^/||; s|/|_|g').o"; }

# 1) Sanitized + instrumented build of the modules (the fuzzed code), DWARF 3.
FZ=build/fuzz/obj
FFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link"
compile "$FZ" "$FFLAGS $INCS" "$FFLAGS $DEFS $INCS" $CORE_SRCS $MODULE_SRCS $TESS_SRCS \
  mayhem/lsan_off.cc
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build/fuzz/standalone_main.o

CORE_OBJS=""; for s in $CORE_SRCS; do CORE_OBJS="$CORE_OBJS $(obj $FZ $s)"; done
CORE_OBJS="$CORE_OBJS $(obj $FZ mayhem/lsan_off.cc)"
TESS_OBJS=""; for s in $TESS_SRCS; do TESS_OBJS="$TESS_OBJS $(obj $FZ $s)"; done

# 2) Harnesses: target name -> module sources it links.
declare -A TARGET_SRCS=(
  [le_path_svg]="$M/le_path/le_path.cpp"
  [le_2d_encoder]="$M/le_2d/le_2d_encoder.cpp"
  [le_parameter_store_json]="$M/le_parameter_store/le_parameter_store.cpp"
  [le_tessellator]="$M/le_tessellator/le_tessellator.cpp"
  [le_font]="$M/le_font/le_font.cpp $M/le_font/3rdparty/stb_truetype.cpp $M/le_path/le_path.cpp"
  [le_pixels]="$M/le_pixels/le_pixels.cpp $M/le_pixels/3rdparty/stb_image_implementation.cpp"
  [le_bspline]="$M/le_bspline/le_bspline.cpp"
)
for t in "${!TARGET_SRCS[@]}"; do
  objs=""; for s in ${TARGET_SRCS[$t]}; do objs="$objs $(obj $FZ $s)"; done
  [ "$t" = le_tessellator ] && objs="$objs $TESS_OBJS"
  h=mayhem/harnesses/fuzz_$t.cpp
  $CXX -std=c++20 $FFLAGS $DEFS $INCS -c "$h" -o "build/fuzz/fuzz_$t.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build/fuzz/fuzz_$t.o" $objs $CORE_OBJS \
    -ldl -lpthread -o "$SRC/fuzz_$t"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS build/fuzz/standalone_main.o "build/fuzz/fuzz_$t.o" $objs $CORE_OBJS \
    -ldl -lpthread -o "$SRC/fuzz_$t-standalone"
done

# 3) KAT oracle probe (mayhem/test.sh runs it), with normal flags: a separate, unsanitized build.
TS=build/test/obj
TFLAGS="-O1 -g $COVERAGE_FLAGS"
compile "$TS" "$TFLAGS $INCS" "$TFLAGS $DEFS $INCS" $CORE_SRCS $MODULE_SRCS $TESS_SRCS mayhem/kat/island_kat.cpp
tobjs=""; for s in $CORE_SRCS $M/le_path/le_path.cpp $M/le_2d/le_2d_encoder.cpp \
  $M/le_parameter_store/le_parameter_store.cpp $M/le_tessellator/le_tessellator.cpp $TESS_SRCS \
  $M/le_bspline/le_bspline.cpp mayhem/kat/island_kat.cpp; do tobjs="$tobjs $(obj $TS $s)"; done
$CXX $COVERAGE_FLAGS $tobjs -ldl -lpthread -o "$SRC/island_kat"

ls -l "$SRC"/fuzz_* "$SRC/island_kat"
