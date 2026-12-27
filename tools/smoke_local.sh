#!/usr/bin/env bash
# smoke_local.sh — Windows 本机编译引擎 + 冒烟测试（zig c++ 免安装，无需 macOS/MSVC）
# 前置：tools/zig/ 下已解压 zig（zig-windows-x86_64-*）；tools/thirdparty/zlib-1.3.1/ 已解压。
# 用法：在 workspace 根目录执行  bash tools/smoke_local.sh
set -euo pipefail
cd "$(dirname "$0")/.."

ZIG="${ZIG:-tools/zig/zig-windows-x86_64-0.13.0/zig.exe}"
[ -f "$ZIG" ] || { echo "错误：找不到 zig：$ZIG（先解压 tools/zig/zig.zip）" >&2; exit 1; }

ZLIB=tools/thirdparty/zlib-1.3.1
INC=(-Iapp "-I$ZLIB" -Iengine/efcore/script -Iengine/efcore/resource -Iengine/efcore/runtime)

mkdir -p build
echo "[smoke] 编译 C++（zig c++）..."
OBJS=()
for src in engine/efcore/script/script_vm.cpp engine/efcore/resource/resource.cpp \
           engine/efcore/runtime/runtime.cpp engine/efcore/runtime/runtime_bridge.cpp \
           tests/smoke_main.cpp; do
  obj="build/$(basename "$src" .cpp).o"
  "$ZIG" c++ -std=c++17 -O2 -Wall "${INC[@]}" -c "$src" -o "$obj"
  OBJS+=("$obj")
done

echo "[smoke] 编译 zlib（zig cc）..."
for src in adler32 crc32 inflate inftrees inffast zutil uncompr; do
  obj="build/z_$src.o"
  "$ZIG" cc -O2 -I"$ZLIB" -c "$ZLIB/$src.c" -o "$obj"
  OBJS+=("$obj")
done

echo "[smoke] 链接..."
"$ZIG" c++ -O2 "${OBJS[@]}" -o build/efsmoke.exe

echo "[smoke] 运行（全量脚本驱动 + save/load + PNG 解码）..."
./build/efsmoke.exe import import/st/bg_scl001a01_00_n.png
