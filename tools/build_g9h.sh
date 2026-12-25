#!/bin/sh
# 交叉构建入口：默认全静态；只在Orin编译，不部署或操作板端外设。
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${G9H_TOOLCHAIN_ROOT:=/gcc_linaro_7.3.1/gcc_linaro/gcc-linaro-7.3.1-2018.05-x86_64_aarch64-linux-gnu}"
test -x "$G9H_TOOLCHAIN_ROOT/bin/aarch64-linux-gnu-g++" || {
    echo 'Set G9H_TOOLCHAIN_ROOT to the extracted Linaro toolchain directory' >&2
    exit 1
}
cmake -S "$ROOT" -B "$ROOT/build-g9h" \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/g9h.cmake" \
    -DG9H_TOOLCHAIN_ROOT="$G9H_TOOLCHAIN_ROOT" \
    -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_UI="${ENABLE_UI:-ON}" \
    -DENABLE_SOCKET_IO="${ENABLE_SOCKET_IO:-ON}" \
    -DMUSICSYNC_FULL_STATIC="${MUSICSYNC_FULL_STATIC:-ON}"
cmake --build "$ROOT/build-g9h" -j "${BUILD_JOBS:-2}"
