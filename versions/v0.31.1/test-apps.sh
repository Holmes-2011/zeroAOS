#!/usr/bin/env bash
# v0.31.1：预览 / 零度播放器 两个基础应用的 GUI 测试（单独一台 QEMU，避免和别的测试抢镜像写锁）
set -u
cd "$(dirname "$0")" || exit 1

CDEV="${CDEV:-$HOME/Documents/Harness WorkSpace/c-dev-apps}"
LAUNCHER="$CDEV/toolchain/qemu-i386"
BIOS_DIR=""
for d in "/Applications/UTM.app/Contents/Resources/qemu" "$HOME/Applications/UTM.app/Contents/Resources/qemu"; do
    if [ -z "$BIOS_DIR" ] && [ -d "$d" ]; then BIOS_DIR="$d"; fi
done
[ -n "$BIOS_DIR" ] || BIOS_DIR="/Applications/UTM.app/Contents/Resources/qemu"
if command -v qemu-system-i386 >/dev/null 2>&1; then
    QEMU="$(command -v qemu-system-i386)"; EXTRA=()
else
    QEMU="$LAUNCHER"; EXTRA=(-L "$BIOS_DIR")
    if [ ! -d /Applications/UTM.app/Contents/Frameworks ] && [ -d "$HOME/Applications/UTM.app/Contents/Frameworks" ]; then
        export DYLD_FRAMEWORK_PATH="$HOME/Applications/UTM.app/Contents/Frameworks${DYLD_FRAMEWORK_PATH:+:$DYLD_FRAMEWORK_PATH}"
    fi
fi

IMG="${APPS_IMAGE:-build-autostart/os-image.bin}"
if [ ! -f "$IMG" ]; then
    make AUTO_DESKTOP=1 BUILD=build-autostart >/dev/null 2>&1 || exit 1
    IMG=build-autostart/os-image.bin
fi
LOG=build/apps-test.log
PPM="${TMPDIR:-/tmp}/zeroos-preview-$$.ppm"
PPM2="${TMPDIR:-/tmp}/zeroos-player-$$.ppm"
SOCK="${TMPDIR:-/tmp}/zeroos-apps-$$.sock"
rm -f "$LOG" "$PPM" "$PPM2" "$SOCK"
PASS=0; FAIL=0
check() { if eval "$2"; then echo "[通过] $1"; PASS=$((PASS+1)); else echo "[失败] $1"; FAIL=$((FAIL+1)); fi; }

(
    sleep 4.4
    echo "sendkey spc"
    sleep 1.2
    echo "screendump $PPM2"
    sleep 2.2
    echo "screendump $PPM"
    sleep 0.6
    echo quit
) | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -M pc -m 32 \
    -usb -device usb-tablet,bus=usb-bus.0 \
    -qmp unix:"$SOCK",server,nowait \
    -drive format=raw,file="$IMG",index=0 \
    -serial file:"$LOG" -display none -monitor stdio >/dev/null 2>&1 &
QPID=$!
sleep 3.0
python3 qmp_mouse.py "$SOCK" move 376 652 down up >/dev/null 2>&1 || true
sleep 2.6
python3 qmp_mouse.py "$SOCK" move 272 652 down up >/dev/null 2>&1 || true
wait "$QPID" 2>/dev/null
echo "---- 串口 ----"; grep -E "wm: player" "$LOG" || true
echo "----------------------------"
check "预览：点图标后窗口出现（demo.img 文件画面太阳像素）" \
      "[ -f '$PPM' ] && [ \"\$(python3 count_pixels.py '$PPM' 160 100 700 480 255 226 150 2)\" -gt 400 ]"
check "播放器：空格开始播放（串口 player playing）" \
      "grep -qF 'wm: player playing track=' '$LOG'"
check "播放器：窗口出现（深色正文像素）" \
      "[ -f '$PPM2' ] && [ \"\$(python3 count_pixels.py '$PPM2' 330 190 740 400 15 20 32 2)\" -gt 3000 ]"
echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
