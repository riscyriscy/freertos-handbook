#!/bin/bash
# Builds and runs the power cut test of littlefs on the host. SAN=address,undefined adds a sanitizer.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
ex=$(cd "$here/.." && pwd)
lfs=$ex/third_party/littlefs
out=${OUT:-$here/out}
mkdir -p "$out"
flags=(-std=gnu11 -O1 -g "-fmacro-prefix-map=$ex/=")
if [ -n "${SAN:-}" ]; then
    flags+=("-fsanitize=$SAN" -fno-omit-frame-pointer)
fi
# littlefs is third party code: its warnings are not ours to fix, and its trace lines are off.
gcc "${flags[@]}" -w -DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR -I"$lfs" -c "$lfs/lfs.c" -o "$out/lfs.o"
gcc "${flags[@]}" -w -DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR -I"$lfs" -c "$lfs/lfs_util.c" -o "$out/lfs_util.o"
gcc "${flags[@]}" -Wall -Wextra -Wshadow -I"$lfs" "$here/lfs_cut.c" "$out/lfs.o" "$out/lfs_util.o" -o "$out/lfs_cut"
"$out/lfs_cut"
