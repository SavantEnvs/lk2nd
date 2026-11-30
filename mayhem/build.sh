#!/usr/bin/env bash
#
# mayhem/build.sh — host fuzz harnesses for lk2nd's untrusted-input parsers.
#
# lk2nd is ARM bootloader firmware with no host build of its own, so this compiles
# the parsing sources (ext2/fs/bio, lib/partition, libfdt, libufdt, zlib_inflate,
# extlinux, platform/msm_shared/dev_tree.c) unmodified on the host against LK's
# own headers (-nostdinc; LK's include/ shadows libc) and links them against glibc,
# with a small shim (mayhem/harnesses/lk_stubs.c) for LK kernel services.
# dev_tree.c stores pointers in uint32_t, so its targets are built -m32 like the
# bootloader; everything else is 64-bit.
#
# Outputs (in /mayhem/mayhem/out, gitignored): fuzz_<t> (libFuzzer) and fuzz_<t>-standalone per target,
# plus lk2nd_selftest (normal flags) which mayhem/test.sh runs.
set -euo pipefail
shopt -s inherit_errexit
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${SRC:=/mayhem}"
cd "$SRC"

H=mayhem/harnesses
OUT="$SRC/mayhem/out"
OBJ="$SRC/mayhem/out/obj"
mkdir -p "$OUT" "$OBJ"

RESDIR="$($CC -print-resource-dir)"
LK_INC=(-nostdinc -isystem "$RESDIR/include"
  -Iinclude -Ilk2nd/include -Ilib/libfdt -Ilib/libufdt/include -Ilib/libufdt/sysdeps/include
  -Iarch/arm/include -Iplatform/msm_shared/include -Iplatform/msm_shared -Iplatform/msm8916/include
  -Itarget/msm8916/include -Idev/panel/msm -Iapp/aboot)
LK_DEF=(-DDEBUG=1 -DWITH_LIB_BIO=1 -DWITH_LIB_FS_EXT2=1 -DDEVICE_TREE=1 -DARCH_ARM
  -DARM_CPU_CORE_A7=1 -DLK2ND_BOOT_MEM_SIZE=0x03200000 -DLK2ND_VERSION='"mayhem"'
  -D_SIZE_T_DEFINED_)
WARN=(-w -fno-builtin-printf -fno-strict-aliasing -std=gnu11)

FS_SRCS="lib/fs/fs.c lib/fs/debug.c lib/fs/ext2/ext2.c lib/fs/ext2/dir.c lib/fs/ext2/io.c lib/fs/ext2/file.c
  lib/bio/bio.c lib/bio/mem.c lib/bio/subdev.c lib/bcache/bcache.c"
FDT_SRCS="$(ls lib/libfdt/*.c)"
UFDT_SRCS="$(ls lib/libufdt/*.c) lib/libufdt/sysdeps/libufdt_sysdeps_vendor.c"
ZLIB_SRCS="lib/zlib_inflate/decompress.c lib/zlib_inflate/inflate.c lib/zlib_inflate/inftrees.c
  lib/zlib_inflate/inffast.c lib/zlib_inflate/zutil.c lib/zlib_inflate/adler32.c lib/zlib_inflate/crc32.c"

# objs <outdir> <cflags...> -- <sources...> : compile each source, echo the object list
objs() {
  local d="$1"; shift
  local flags=()
  while [ "$1" != "--" ]; do flags+=("$1"); shift; done; shift
  mkdir -p "$d"
  local list=()
  for s in "$@"; do
    local o="$d/$(echo "$s" | tr '/' '_').o"
    local extra=()
    case "$s" in
      lib/zlib_inflate/*|*/fuzz_gzip.c|*/selftest.c|lk2nd/boot/extlinux.c) extra=(-Ilib/zlib_inflate) ;;
      # libufdt's property-name string hash relies on wrapping int arithmetic and
      # overflows on every overlay; relax only that check, only in that file.
      lib/libufdt/ufdt_prop_dict.c) extra=(-fno-sanitize=signed-integer-overflow) ;;
      # ARMv7 (LK runs with SCTLR.A clear) does unaligned word access in hardware;
      # dev_tree.c clears the DTB magic through an unaligned uint32_t store.
      platform/msm_shared/dev_tree.c) extra=(-fno-sanitize=alignment) ;;
    esac
    $CC "${flags[@]}" "${extra[@]}" "${LK_INC[@]}" "${LK_DEF[@]}" "${WARN[@]}" -c "$s" -o "$o" >&2
    list+=("$o")
  done
  echo "${list[@]}"
}

# target <name> <arch-flag> <sources...>  (harness is $H/fuzz_<name>.c)
target() {
  local name="$1" arch="$2"; shift 2
  local fl=($arch $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link)
  local o
  o=$(objs "$OBJ/$name" "${fl[@]}" -- "$H/fuzz_$name.c" "$H/lk_stubs.c" "$@")
  local base=($arch $SANITIZER_FLAGS $DEBUG_FLAGS)
  $CXX "${base[@]}" -c mayhem/lsan_off.cc -o "$OBJ/$name/lsan_off.o"
  $CC "${base[@]}" -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/$name/standalone_main.o"
  $CXX "${base[@]}" $LIB_FUZZING_ENGINE $o "$OBJ/$name/lsan_off.o" -o "$OUT/fuzz_$name"
  $CXX "${base[@]}" $o "$OBJ/$name/lsan_off.o" "$OBJ/$name/standalone_main.o" -o "$OUT/fuzz_$name-standalone"
}

target ext2       -m64 $FS_SRCS
target partition  -m64 lib/partition/partition.c lib/bio/bio.c lib/bio/mem.c lib/bio/subdev.c
target fdt        -m64 $FDT_SRCS
target ufdt       -m64 $FDT_SRCS $UFDT_SRCS
target gzip       -m32 $ZLIB_SRCS
target extlinux   -m32 lk2nd/boot/extlinux.c lib/fs/fs.c lib/bio/bio.c lib/bio/mem.c $ZLIB_SRCS $H/extlinux_stubs.c $FDT_SRCS
# partition_parser.c wants platform/msm_shared's crc32.h, not zlib's (no -Ilib/zlib_inflate here)
target gpt        -m64 platform/msm_shared/crc32.c
target dt_appended -m32 platform/msm_shared/dev_tree.c lib/libc/string/memscpy.c $H/dt_stubs.c $FDT_SRCS $UFDT_SRCS
target dt_table    -m32 platform/msm_shared/dev_tree.c lib/libc/string/memscpy.c $H/dt_stubs.c $FDT_SRCS $UFDT_SRCS

# Functional self-test (known-answer tests over the same LK code), NORMAL flags.
# lk2nd_selftest is 64-bit (zlib_inflate's ILP32-typed allocator hook is only a warning
# without sanitizers); lk2nd_dt_selftest is -m32 because dev_tree.c keeps pointers,
# even to stack copies, in uint32_t fields.
t=$(objs "$OBJ/selftest" -m64 -O1 -Wno-error=incompatible-function-pointer-types $COVERAGE_FLAGS -- \
  mayhem/tests/selftest.c "$H/lk_stubs.c" $FS_SRCS $ZLIB_SRCS $FDT_SRCS $UFDT_SRCS lib/partition/partition.c)
$CC -m64 -O1 $COVERAGE_FLAGS $t -o "$OUT/lk2nd_selftest"
t=$(objs "$OBJ/dt_selftest" -m32 -O1 -DSELFTEST_DT $COVERAGE_FLAGS -- \
  mayhem/tests/selftest.c "$H/lk_stubs.c" platform/msm_shared/dev_tree.c lib/libc/string/memscpy.c \
  "$H/dt_stubs.c" $FDT_SRCS $UFDT_SRCS)
$CC -m32 -O1 $COVERAGE_FLAGS $t -o "$OUT/lk2nd_dt_selftest"
# GPT: drives partition_read_table() through the gpt harness's mmc_read() over a fixture.
t=$(objs "$OBJ/gpt_selftest" -m64 -O1 -DSELFTEST_GPT $COVERAGE_FLAGS -- \
  mayhem/tests/selftest.c "$H/fuzz_gpt.c" "$H/lk_stubs.c" platform/msm_shared/crc32.c)
$CC -m64 -O1 $COVERAGE_FLAGS $t -o "$OUT/lk2nd_gpt_selftest"
echo "build.sh: done"
