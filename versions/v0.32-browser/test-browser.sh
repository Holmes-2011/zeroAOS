#!/usr/bin/env bash
# v0.32：Browser 应用测试（打开 aos://home、渲染链接、按 1 跳转 fs://home.html）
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
IMG="${BROWSER_IMAGE:-build-autostart/os-image.bin}"
[ -f "$IMG" ] || { make AUTO_DESKTOP=1 BUILD=build-autostart >/dev/null 2>&1 || exit 1; IMG=build-autostart/os-image.bin; }
LOG=build/browser-test.log
PPM="${TMPDIR:-/tmp}/zeroos-browser-$$.ppm"
SOCK="${TMPDIR:-/tmp}/zeroos-browser-$$.sock"
rm -f "$LOG" "$PPM" "$SOCK"
PASS=0; FAIL=0
check() { if eval "$2"; then echo "[通过] $1"; PASS=$((PASS+1)); else echo "[失败] $1"; FAIL=$((FAIL+1)); fi; }

"$QEMU" ${EXTRA[@]+"${EXTRA[@]}"} -M pc -m 64 -vga std \
    -usb -device usb-tablet,bus=usb-bus.0 \
    -qmp unix:"$SOCK",server,nowait \
    -drive format=raw,file="$IMG",index=0 \
    -serial file:"$LOG" -display none -monitor none &
QPID=$!
for _ in $(seq 1 50); do [ -S "$SOCK" ] && break; sleep 0.1; done
sleep 3.6
python3 - "$SOCK" "$PPM" <<'PY'
import socket, json, sys, time
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
for _ in range(50):
    try: s.connect(sys.argv[1]); break
    except OSError: time.sleep(0.1)
f = s.makefile('rw')
def cmd(o):
    f.write(json.dumps(o) + "\n"); f.flush()
    while True:
        line = f.readline()
        if not line: return None
        msg = json.loads(line)
        if 'return' in msg or 'error' in msg: return msg
cmd({"execute": "qmp_capabilities"})
def move(x, y):
    cmd({"execute": "input-send-event", "arguments": {"events": [
        {"type": "abs", "data": {"axis": "x", "value": int(x / 1024 * 32767)}},
        {"type": "abs", "data": {"axis": "y", "value": int(y / 768 * 32767)}}]}})
def click():
    cmd({"execute": "input-send-event", "arguments": {"events": [{"type": "btn", "data": {"down": True, "button": "left"}}]}})
    time.sleep(0.08)
    cmd({"execute": "input-send-event", "arguments": {"events": [{"type": "btn", "data": {"down": False, "button": "left"}}]}})
# Browser 图标在 (448, 620) 附近（1024x768）
move(480, 650); time.sleep(0.25); move(480, 645); time.sleep(0.15); click()
time.sleep(1.2)
cmd({"execute": "screendump", "arguments": {"filename": sys.argv[2]}})
time.sleep(0.4)
cmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": "1"}]}})
time.sleep(1.0)
PY
kill "$QPID" 2>/dev/null
wait "$QPID" 2>/dev/null

echo "---- 串口（browser）----"
grep -E "browser: open" "$LOG" | head -5 || true
echo "------------------------"
check "浏览器：点击图标后打开 aos://home" "grep -qF 'browser: open aos://home' '$LOG'"
check "浏览器：页面解析出链接（links 数 > 0）" "grep -qE 'browser: open aos://home \\([0-9]+ lines, [1-9][0-9]* links\\)' '$LOG'"
check "浏览器：按 1 跳转到 fs://home.html" "grep -qF 'browser: open fs://home.html' '$LOG'"
check "浏览器：地址栏渲染（深色底 + 蓝色 URL 文本）" \
      "[ -f '$PPM' ] && [ \"\$(python3 count_pixels.py '$PPM' 228 128 872 160 27 36 48 2)\" -gt 100 ]"
check "浏览器：链接文本渲染（蓝色链接像素）" \
      "[ -f '$PPM' ] && [ \"\$(python3 count_pixels.py '$PPM' 228 160 872 480 89 168 240 2)\" -gt 50 ]"
echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
