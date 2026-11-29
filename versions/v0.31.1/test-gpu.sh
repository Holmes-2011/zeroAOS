#!/usr/bin/env bash
# v0.31.1：virtio-gpu 2D 驱动测试：不再依赖 VBE LFB，画面通过 GPU 资源扫描输出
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
IMG="${GPU_IMAGE:-build-autostart/os-image.bin}"
if [ ! -f "$IMG" ]; then make AUTO_DESKTOP=1 BUILD=build-autostart >/dev/null 2>&1 || exit 1; IMG=build-autostart/os-image.bin; fi
LOG=build/gpu-test.log
PPM="${TMPDIR:-/tmp}/zeroos-gpu-$$.ppm"
SOCK="${TMPDIR:-/tmp}/zeroos-gpu-$$.sock"
rm -f "$LOG" "$PPM" "$SOCK"
PASS=0; FAIL=0
check() { if eval "$2"; then echo "[通过] $1"; PASS=$((PASS+1)); else echo "[失败] $1"; FAIL=$((FAIL+1)); fi; }

(
    sleep 4.5
    echo "screendump $PPM"
    sleep 0.6
    echo quit
) | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -nodefaults -vga none -device virtio-vga \
    -cpu Skylake-Client -smp 1 -machine pc,vmport=off,hpet=off -accel tcg -m 64 \
    -usb -device usb-tablet,bus=usb-bus.0 -qmp unix:"$SOCK",server,nowait \
    -drive format=raw,file="$IMG",index=0 \
    -serial file:"$LOG" -display none -monitor stdio >/dev/null 2>&1 &
GPID=$!
sleep 3.4
python3 qmp_mouse.py "$SOCK" move 400 300 down up >/dev/null 2>&1 || true
wait "$GPID" 2>/dev/null

echo "---- 串口 ----"
grep -E "gpu:|graphics:" "$LOG" | head -8 || true
echo "----------------------------"
check "virtio-gpu：驱动走 modern PCI 初始化成功" "grep -qF 'virtio-gpu 2D ready (modern PCI)' '$LOG'"
check "virtio-gpu：主机显示尺寸已读到" "grep -qF 'gpu: host display ' '$LOG'"
check "virtio-gpu：扫出画面里有 Terminal 图标磁贴像素" \
      "[ -f '$PPM' ] && [ \"\$(python3 count_pixels.py '$PPM' 0 0 1024 768 69 125 194 1)\" -gt 30 ]"
check "virtio-gpu：扫出画面里有任务栏 Exit 红色像素" \
      "[ -f '$PPM' ] && [ \"\$(python3 count_pixels.py '$PPM' 940 735 1024 768 192 80 80 1)\" -gt 10 ]"
check "virtio-gpu：光标在 GPU 模式下可见（白色描边 + 黑色箭头）" \
      "[ -f '$PPM' ] && [ \"\$(python3 count_pixels.py '$PPM' 396 296 420 324 255 255 255 1)\" -gt 0 ] && [ \"\$(python3 count_pixels.py '$PPM' 396 296 420 324 0 0 0 1)\" -gt 20 ]"
echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
