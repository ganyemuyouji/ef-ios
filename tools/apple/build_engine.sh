#!/usr/bin/env bash
# build_engine.sh — macOS 上编译 efcore 为静态库（供 Xcode 链接或无头测试）
# 运行环境：macOS 14.5+、Xcode 16+（clang++）
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
ENGINE_DIR="$REPO_DIR/engine/efcore"
BUILD_DIR="$REPO_DIR/build/macos"
OUT_DIR="$REPO_DIR/build/macos/lib"

echo "[build_engine] 输出目录：$OUT_DIR"
mkdir -p "$BUILD_DIR" "$OUT_DIR"

CXX="${CXX:-clang++}"
CXXFLAGS="-std=c++17 -O2 -Wall -Wextra -I$ENGINE_DIR/archive -I$ENGINE_DIR/script -I$ENGINE_DIR/resource -I$ENGINE_DIR/runtime -I$REPO_DIR/app"

SRCS=(
  "$ENGINE_DIR/script/script_vm.cpp"
  "$ENGINE_DIR/resource/resource.cpp"
  "$ENGINE_DIR/runtime/runtime.cpp"
  "$ENGINE_DIR/runtime/runtime_bridge.cpp"
  "$ENGINE_DIR/runtime/runtime_save_load.cpp"
  "$ENGINE_DIR/audio/audio_decode.cpp"
)
# archive/paz_archive.cpp 不再参与构建：设备端只读解包后的明文资产，
# PAZ 读取仅作格式参考保留源码（见 docs/使用说明.md）。
# PNG 解码依赖 zlib：iOS/macOS 系统自带 libz，在最终可执行文件链接时
# 加入 -lz（Xcode: Link Binary With Libraries 加入 libz.tbd）。

OBJS=()
for src in "${SRCS[@]}"; do
  name="$(basename "$src" .cpp).o"
  obj="$BUILD_DIR/$name"
  echo "[build_engine] BEGIN 编译 $src -> $obj"
  rc=0
  $CXX $CXXFLAGS -c "$src" -o "$obj" || rc=$?
  if [ "$rc" -ne 0 ]; then
    echo "[build_engine] FAILED $name (exit $rc)"
    exit "$rc"
  fi
  echo "[build_engine] OK $name"
  OBJS+=("$obj")
done

lib="$OUT_DIR/libefcore.a"
echo "[build_engine] 打包静态库 $lib"
libtool -static -o "$lib" "${OBJS[@]}"
echo "[build_engine] 完成：$lib"
echo "提示：在 Xcode 中链接 libefcore.a，并把 engine/efcore/* 加入 HEADER_SEARCH_PATHS。"
