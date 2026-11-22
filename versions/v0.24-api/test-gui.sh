#!/usr/bin/env bash
# v0.24：图形终端测试
#  1) 开机直接进桌面，终端窗口渲染 help
#  2) ESC 不再退回文本模式
#  3) 任务栏 Exit 关机（ACPI）
set -u
cd "$(dirname "$0")" || exit 1
QEMU="${QEMU:-$HOME/Documents/Harness WorkSpace/c-dev-apps/toolchain/qemu-i386}"
LOG=build/gui-test.log
PPM="${TMPDIR:-/tmp}/zeroos-gui-$$.ppm"
SOCK="${TMPDIR:-/tmp}/zeroos-gui-$$.sock"
PASS=0; FAIL=0
check() { if eval "$2"; then echo "[通过] $1"; PASS=$((PASS+1)); else echo "[失败] $1"; FAIL=$((FAIL+1)); fi; }

IMG="${GUI_IMAGE:-build/os-image.bin}"
if [ ! -f "$IMG" ]; then
    rm -rf build
    if ! make AUTO_DESKTOP=1 >/tmp/gui-build.log 2>&1; then
        echo "构建失败"; tail -20 /tmp/gui-build.log; exit 1
    fi
    IMG=build/os-image.bin
fi
echo "镜像: $IMG"
rm -f "$LOG" "$PPM" "$SOCK"

(
    sleep 3
    for k in h e l p; do echo "sendkey $k"; sleep 0.05; done
    echo "sendkey ret"
    sleep 2
    echo "screendump $PPM"
    sleep 0.5
    echo "sendkey esc"          # 自启桌面里 ESC 应该无效
    sleep 0.8
    echo "screendump ${PPM%.ppm}-esc.ppm"
    sleep 0.3
    echo quit
) | "$QEMU" -L /Applications/UTM.app/Contents/Resources/qemu -M pc -m 16 \
    -usb -device usb-tablet,bus=usb-bus.0 \
    -qmp unix:"$SOCK",server,nowait \
    -drive format=raw,file="$IMG" \
    -serial file:"$LOG" -display none -monitor stdio >/dev/null 2>&1 &
QPID=$!
sleep 6.5
python3 qmp_mouse.py "$SOCK" move 990 754 down up >/dev/null 2>&1 || true
wait "$QPID" 2>/dev/null

check "GUI：开机直接进桌面" "grep -qF 'graphical session' '$LOG'"
check "GUI：ESC 不再退回文本模式" "! grep -qF 'desktop: closed' '$LOG'"
check "GUI：Exit 触发了关机" "grep -qF 'powering off' '$LOG'"
check "GUI：终端底色 + 文字都画出来了" "python3 - '$PPM' <<'PY'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB')
dark = light = 0
for x in range(30, 780, 3):
    for y in range(90, 590, 3):
        p = im.getpixel((x, y))
        if p == (14, 17, 22): dark += 1
        elif p == (216, 222, 233): light += 1
raise SystemExit(0 if dark > 3000 and light > 300 else 1)
PY"
echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
