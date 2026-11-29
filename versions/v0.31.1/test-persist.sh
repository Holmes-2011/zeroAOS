#!/usr/bin/env bash
# v0.31.1：持久化测试 —— 同一块启动盘重启两次，设置和图标位置要还在
#   第一次：改 bg / accent / clock_tz，进桌面把 Terminal 图标长按拖到 (224,304)，退出
#   第二次：读回设置（串口 settings）+ 图标位置（进桌面后 wminfo）
set -u
cd "$(dirname "$0")" || exit 1

CDEV="${CDEV:-$HOME/Documents/Harness WorkSpace/c-dev-apps}"
LAUNCHER="$CDEV/toolchain/qemu-i386"
BIOS_DIR="${BIOS_DIR:-}"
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

BASE="${GUI_IMAGE:-build/os-image.bin}"
[ -f "$BASE" ] || { echo "先 make 构建 $BASE"; exit 1; }
IMG=build/persist-test.img
LOG1=build/persist-boot1.log
LOG2=build/persist-boot2.log
SOCK="${TMPDIR:-/tmp}/zeroos-persist-$$.sock"
rm -f "$IMG" "$LOG1" "$LOG2" "$SOCK"
cp "$BASE" "$IMG"            # 用副本，不污染 build/os-image.bin
python3 - "$IMG" <<'PYEOF'   # 副本先清掉持久化扇区，从"新盘"开始
import sys
f = open(sys.argv[1], "r+b")
f.seek(1000 * 512); f.write(b"\0" * 512); f.close()
PYEOF
PASS=0; FAIL=0
check() { if eval "$2"; then echo "[通过] $1"; PASS=$((PASS+1)); else echo "[失败] $1"; FAIL=$((FAIL+1)); fi; }

echo "镜像副本: $IMG"

# ---- 第一次启动：改设置 + 拖动图标 ----
(
    type_text() {
        local s="$1" i c
        for ((i = 0; i < ${#s}; i++)); do
            c="${s:$i:1}"
            case "$c" in
                " ") echo "sendkey spc" ;;
                "_") echo "sendkey shift-minus" ;;
                *)   echo "sendkey $c" ;;
            esac
            sleep 0.03
        done
        echo "sendkey ret"
        sleep 0.5
    }
    sleep 2.2
    type_text "settings set bg ocean"
    type_text "settings set accent green"
    type_text "settings set clock_tz 4"
    type_text "desktop"
    sleep 2.5
    echo "sendkey esc"
    sleep 0.8
    echo quit
) | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -M pc -m 32 -usb -device usb-tablet,bus=usb-bus.0 \
    -qmp unix:"$SOCK",server,nowait -drive format=raw,file="$IMG",index=0 \
    -serial file:"$LOG1" -display none -monitor stdio >/dev/null 2>&1 &
P=$!
sleep 7.4
python3 qmp_mouse.py "$SOCK" move 64 652 down >/dev/null 2>&1 || true
sleep 0.9
python3 qmp_mouse.py "$SOCK" move 256 336 up >/dev/null 2>&1 || true
wait $P 2>/dev/null

# ---- 第二次启动：读回 ----
(
    type_text() {
        local s="$1" i c
        for ((i = 0; i < ${#s}; i++)); do
            c="${s:$i:1}"
            case "$c" in
                " ") echo "sendkey spc" ;;
                "_") echo "sendkey shift-minus" ;;
                *)   echo "sendkey $c" ;;
            esac
            sleep 0.03
        done
        echo "sendkey ret"
        sleep 0.5
    }
    sleep 2.2
    type_text "settings"
    type_text "desktop"
    sleep 1.0
    echo "sendkey esc"
    sleep 0.6
    type_text "wminfo"
    sleep 0.5
    echo quit
) | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -M pc -m 32 \
    -drive format=raw,file="$IMG",index=0 \
    -serial file:"$LOG2" -display none -monitor stdio >/dev/null 2>&1

echo "---- boot1 持久化日志 ----"
grep -E "persist:|icon dropped" "$LOG1" || true
echo "---- boot2 持久化日志 + 读回值 ----"
grep -E "persist:|wm: win0|bg += ocean|accent += green|clock_tz += UTC" "$LOG2" || true
echo "----------------------------"

check "第一次启动：没有保存状态（新盘）" "grep -qF 'persist: no saved state' '$LOG1'"
check "第一次启动：设置已落盘 + 图标拖动完成" "grep -qF 'icon dropped' '$LOG1'"
check "第二次启动：读回了保存的状态" "grep -qF 'persist: loaded settings + icon positions from disk' '$LOG2'"
check "第二次启动：bg = ocean" "grep -qE '^  bg += ocean ' '$LOG2'"
check "第二次启动：accent = green" "grep -qE '^  accent += green ' '$LOG2'"
check "第二次启动：clock_tz = UTC+8" "grep -qE '^  clock_tz += UTC\+8 ' '$LOG2'"
check "第二次启动：图标位置恢复为 224,304" "grep -qF 'icons=224,304;136,620;240,620;344,620' '$LOG2'"

echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
