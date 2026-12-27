#!/usr/bin/env bash
# gen_project.sh — 用 XcodeGen 生成 Xcode 项目（macOS 14.5+、Xcode 16+）
# 运行前：brew install xcodegen
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
APP_DIR="$REPO_DIR/app"

echo "[gen_project] 使用 XcodeGen 生成 Xcode 项目：$APP_DIR"
if ! command -v xcodegen >/dev/null 2>&1; then
  echo "错误：未找到 xcodegen，请先安装：brew install xcodegen" >&2
  exit 1
fi

cd "$APP_DIR"
xcodegen generate
echo "[gen_project] 完成。请在 Xcode 打开 EfApp.xcodeproj，设置签名（个人团队/自签名），并勾选“文件共享”。"
