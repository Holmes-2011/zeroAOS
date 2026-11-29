#!/usr/bin/env bash
# v0.24：图形终端测试；v0.31.1：桌面应用化
#  1) 开机直接进桌面，桌面上有两个应用图标（Terminal / Settings）
#  2) ESC 不再退回文本模式
#  3) 点桌面 Terminal 图标才打开终端窗口（终端是应用，不是"长在桌面上"）
#  4) 点桌面 Settings 图标打开设置窗口
#  5) 任务栏 Exit 关机（ACPI）
set -u
cd "$(dirname "$0")" || exit 1

CDEV="${CDEV:-$HOME/Documents/Harness WorkSpace/c-dev-apps}"
LAUNCHER="$CDEV/toolchain/qemu-i386"

BIOS_DIR="${BIOS_DIR:-}"
for d in "/Applications/UTM.app/Contents/Resources/qemu" \
         "$HOME/Applications/UTM.app/Contents/Resources/qemu"; do
    if [ -z "$BIOS_DIR" ] && [ -d "$d" ]; then BIOS_DIR="$d"; fi
done
[ -n "$BIOS_DIR" ] || BIOS_DIR="/Applications/UTM.app/Contents/Resources/qemu"

if command -v qemu-system-i386 >/dev/null 2>&1; then
    QEMU="$(command -v qemu-system-i386)"
    EXTRA=()
else
    QEMU="$LAUNCHER"
    EXTRA=(-L "$BIOS_DIR")
    if [ ! -d /Applications/UTM.app/Contents/Frameworks ] \
       && [ -d "$HOME/Applications/UTM.app/Contents/Frameworks" ]; then
        export DYLD_FRAMEWORK_PATH="$HOME/Applications/UTM.app/Contents/Frameworks${DYLD_FRAMEWORK_PATH:+:$DYLD_FRAMEWORK_PATH}"
    fi
fi

LOG=build/gui-test.log
PPM="${TMPDIR:-/tmp}/zeroos-gui-$$.ppm"
SOCK="${TMPDIR:-/tmp}/zeroos-gui-$$.sock"
# v0.31.1：清掉启动盘上的持久化扇区（LBA 1000），保证测试从默认设置开始
zero_persist() {
    python3 - "$1" <<'PYEOF'
import sys
try:
    f = open(sys.argv[1], "r+b")
    f.seek(1000 * 512)
    f.write(b"\0" * 512)
    f.close()
except Exception:
    pass
PYEOF
}

PASS=0; FAIL=0
check() { if eval "$2"; then echo "[通过] $1"; PASS=$((PASS+1)); else echo "[失败] $1"; FAIL=$((FAIL+1)); fi; }

# 自动进桌面的镜像单独放 build-autostart/，不覆盖默认构建
IMG="${GUI_IMAGE:-build-autostart/os-image.bin}"
if [ ! -f "$IMG" ]; then
    if ! make AUTO_DESKTOP=1 BUILD=build-autostart >/tmp/gui-build.log 2>&1; then
        echo "构建失败"; tail -20 /tmp/gui-build.log; exit 1
    fi
fi
zero_persist "$IMG"
echo "镜像: $IMG"
rm -f "$LOG" "$PPM" "$SOCK" \
      "${PPM%.ppm}-icons.ppm" "${PPM%.ppm}-term.ppm" "${PPM%.ppm}-settings.ppm"

# 时间线（秒）：3.0 敲 help；4.5 截"只有桌面图标"；6.2 截"终端窗口"；7.8 截"设置窗口"；9.0 ESC
(
    sleep 3
    for k in h e l p; do echo "sendkey $k"; sleep 0.05; done
    echo "sendkey ret"                       # 终端还没开，这次输入会被忽略（应用模型）
    sleep 1.2
    echo "screendump ${PPM%.ppm}-icons.ppm"
    sleep 1.4
    for k in h e l p; do echo "sendkey $k"; sleep 0.05; done
    echo "sendkey ret"                       # 此时 Terminal 已点开，help 有输出
    sleep 0.8
    echo "screendump ${PPM%.ppm}-term.ppm"
    sleep 1.6
    echo "screendump ${PPM%.ppm}-settings.ppm"
    sleep 1.2
    echo "sendkey esc"          # 自启桌面里 ESC 应该无效
    sleep 0.4
    echo quit
) | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -M pc -m 32 \
    -usb -device usb-tablet,bus=usb-bus.0 \
    -qmp unix:"$SOCK",server,nowait \
    -drive format=raw,file="$IMG" \
    -serial file:"$LOG" -display none -monitor stdio >/dev/null 2>&1 &
QPID=$!

# 4.9 点 Terminal 图标（68,128）→ 7.2 点 Settings 图标（68,280）→ 8.9 点任务栏 Exit（990,754）
sleep 4.9
python3 qmp_mouse.py "$SOCK" move 64 652 down up >/dev/null 2>&1 || true
sleep 1.7
python3 qmp_mouse.py "$SOCK" move 168 652 down up >/dev/null 2>&1 || true
sleep 1.1
python3 qmp_mouse.py "$SOCK" move 990 754 down up >/dev/null 2>&1 || true
wait "$QPID" 2>/dev/null

check "GUI：开机直接进桌面" "grep -qF 'graphical session' '$LOG'"
check "GUI：ESC 不再退回文本模式" "! grep -qF 'desktop: closed' '$LOG'"
check "GUI：任务栏 Exit 触发了关机" "grep -qF 'powering off' '$LOG'"
check "GUI：桌面有四个应用图标（Terminal / Settings / Preview / Player 磁贴颜色）" \
      "python3 check_ppm.py '${PPM%.ppm}-icons.ppm' 36 628 69 125 194 172 628 66 181 124 244 628 207 120 87 348 628 131 100 211"
check "GUI：只有图标、终端还没开（终端窗口位置没有正文像素）" \
      "[ \"\$(python3 count_pixels.py '${PPM%.ppm}-icons.ppm' 30 90 780 590 14 17 22 3)\" -lt 500 ]"
check "GUI：点 Terminal 图标后终端窗口出现（底色 + 文字像素）" \
      "[ \"\$(python3 count_pixels.py '${PPM%.ppm}-term.ppm' 30 90 780 590 14 17 22 3)\" -gt 3000 ] && [ \"\$(python3 count_pixels.py '${PPM%.ppm}-term.ppm' 30 90 780 590 216 222 233 3)\" -gt 300 ]"
check "GUI：点 Settings 图标后设置窗口出现（浅色正文像素）" \
      "[ \"\$(python3 count_pixels.py '${PPM%.ppm}-settings.ppm' 544 154 996 426 236 238 242)\" -gt 200 ]"
echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
