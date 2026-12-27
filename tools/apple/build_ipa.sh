#!/usr/bin/env bash
# build_ipa.sh — 构建未签名 IPA（供 Sideloadly 侧载，个人自用）
# 运行环境：macOS 14.5+、Xcode 16+、已运行 gen_project.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
APP_DIR="$REPO_DIR/app"
BUILD_DIR="$REPO_DIR/build/ipa"

echo "[build_ipa] 构建目录：$BUILD_DIR"
mkdir -p "$BUILD_DIR"

cd "$APP_DIR"

# 若无 Xcode 项目，先生成
if [ ! -d "EfApp.xcodeproj" ]; then
  echo "[build_ipa] 未找到 Xcode 项目，先运行 gen_project.sh"
  "$SCRIPT_DIR/gen_project.sh"
fi

ARCHIVE_PATH="$BUILD_DIR/EfApp.xcarchive"
IPA_OUT="$BUILD_DIR/EfApp.ipa"

echo "[build_ipa] archive..."
xcodebuild -project EfApp.xcodeproj -scheme EfApp \
  -configuration Release -sdk iphoneos \
  -archivePath "$ARCHIVE_PATH" \
  SKIP_INSTALL=NO \
  archive

echo "[build_ipa] 导出 IPA（未签名，Ad Hoc 样式）"
cat > "$BUILD_DIR/ExportOptions.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>method</key>
  <string>ad-hoc</string>
  <key>signingCertificate</key>
  <string>iPhone Distribution</string>
  <key>signingStyle</key>
  <string>manual</string>
  <key>stripSwiftSymbols</key>
  <true/>
  <key>teamID</key>
  <string></string>
  <key>thinForAllDevices</key>
  <false/>
</dict>
</plist>
PLIST

xcodebuild -exportArchive \
  -archivePath "$ARCHIVE_PATH" \
  -exportPath "$BUILD_DIR" \
  -exportOptionsPlist "$BUILD_DIR/ExportOptions.plist"

echo "[build_ipa] 完成：$IPA_OUT"
echo "提示：用 Sideloadly 安装到 iPad；游戏数据通过“文件共享”或 Files 导入。"
echo "注意：本脚本不提供 Apple 证书，也不保证未签名 IPA 在所有设备上可安装。"
