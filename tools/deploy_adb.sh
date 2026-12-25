#!/bin/sh
# 上传交叉编译程序和完整music/曲库；不上传测试工具或分析结果。
# 应用固定部署到/data/musicsync，避免写入只读根分区。
# 每次板端写入完成后，必须登记到docs/BOARD_CHANGES.md。
set -eu
PROJECT_ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ADB_SERIAL=${1:?Usage: sh tools/deploy_adb.sh ADB_SERIAL}
REMOTE_DIR=/data/musicsync
test -f "$PROJECT_ROOT/build-g9h/musicsync"
test -d "$PROJECT_ROOT/music"
adb -s "$ADB_SERIAL" shell "mkdir -p '$REMOTE_DIR/music'"
adb -s "$ADB_SERIAL" push "$PROJECT_ROOT/build-g9h/musicsync" "$REMOTE_DIR/musicsync"
adb -s "$ADB_SERIAL" push "$PROJECT_ROOT/music/." "$REMOTE_DIR/music/"
adb -s "$ADB_SERIAL" shell "chmod 755 '$REMOTE_DIR/musicsync'"
adb -s "$ADB_SERIAL" shell "cd '$REMOTE_DIR' && ./musicsync --version && ls -1 music"
