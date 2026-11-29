#!/usr/bin/env bash
# v0.31.1：设置 app 端到端（真实 QEMU + 绝对指针点击 + 帧缓冲像素校验）
#  1) 从命令行进桌面：只有图标 + 时钟控件，设置窗口隐藏
#  2) 点桌面 Settings 图标打开设置（Theme 页签），改背景 / 终端色 / 阴影
#  3) 切到 Widgets 页签：打开统计控件、关掉时钟控件，截图验证
#  4) reset defaults + 关闭按钮 → 恢复默认并收起窗口
#  5) ESC 回命令行：核对 settings 全部默认、长按拖动 Terminal 图标吸附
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

IMG="${GUI_IMAGE:-build/os-image.bin}"
if [ ! -f "$IMG" ]; then
    if ! make >/tmp/settings-gui-build.log 2>&1; then
        echo "构建失败"; tail -20 /tmp/settings-gui-build.log; exit 1
    fi
fi

LOG=build/settings-gui.log
SOCK="${TMPDIR:-/tmp}/zeroos-settings-$$.sock"
PPM="${TMPDIR:-/tmp}/zeroos-settings-$$.ppm"
rm -f "$LOG" "$SOCK" "$PPM" "${PPM%.ppm}-before.ppm" "${PPM%.ppm}-widgets.ppm"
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

zero_persist "$IMG"
echo "镜像: $IMG"
echo "QEMU: $QEMU"

# 设置窗口：540,150 460x280；页签 y=180..204；Theme 行 y=214/248/282/316/350；
# 值按钮 x=900..988；reset 按钮 y=384..408；关闭按钮 (986,163)
(
    sleep 2.2
    for k in d e s k t o p; do echo "sendkey $k"; sleep 0.03; done
    echo "sendkey ret"
    sleep 1.2
    echo "screendump ${PPM%.ppm}-before.ppm"      # t≈3.4 只有图标 + 时钟控件
    sleep 6.0
    echo "screendump ${PPM%.ppm}-widgets.ppm"     # t≈9.4 Widgets 页：统计开、时钟关（终端还没开）
    sleep 1.5
    echo "screendump $PPM"                        # t≈10.9 Theme 改完 + 终端打开
    sleep 5.6
    echo "sendkey esc"                            # t≈16.5
    sleep 0.8
    for k in s e t t i n g s; do echo "sendkey $k"; sleep 0.03; done
    echo "sendkey ret"
    sleep 0.8
    for k in w m i n f o; do echo "sendkey $k"; sleep 0.03; done
    echo "sendkey ret"
    sleep 0.6
    echo quit
) | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -M pc -m 32 \
    -usb -device usb-tablet,bus=usb-bus.0 \
    -qmp unix:"$SOCK",server,nowait \
    -drive format=raw,file="$IMG",index=0 \
    -serial file:"$LOG" -display none -monitor stdio >/dev/null 2>&1 &
QPID=$!

# 第一批：Settings 图标 → Theme 改背景/终端色/阴影 → Widgets 页签 → 统计开、时钟关
sleep 3.6
python3 qmp_mouse.py "$SOCK" \
    move 168 652 down up \
    move 944 231 down up \
    move 944 299 down up \
    move 944 333 down up \
    move 933 192 down up \
    move 944 333 down up \
    move 944 231 down up >/dev/null 2>&1 || true
# 第二批：点 Terminal 图标打开终端（看绿色文字）
sleep 0.6
python3 qmp_mouse.py "$SOCK" move 64 652 down up >/dev/null 2>&1 || true
# 第三批：点 Settings 图标把设置窗口拿到前台 → reset defaults → 关闭
sleep 0.6
python3 qmp_mouse.py "$SOCK" move 168 652 down up move 600 396 down up move 555 163 down up >/dev/null 2>&1 || true
# 第四批：长按 Terminal 图标 0.9 秒后拖到 (256,336)
sleep 0.4
python3 qmp_mouse.py "$SOCK" move 64 652 down >/dev/null 2>&1 || true
sleep 0.9
python3 qmp_mouse.py "$SOCK" move 256 336 up >/dev/null 2>&1 || true
wait "$QPID" 2>/dev/null

echo "---- 串口（桌面 + 设置）----"
grep -E "desktop:|settings|wm:" "$LOG" | tail -20 || true
echo "-----------------------------"

check "桌面：从命令行进入、ESC 回到 shell" \
      "grep -qF 'desktop: ESC or the Exit button returns to the shell' '$LOG' && grep -qF 'desktop: closed' '$LOG'"
check "设置：进入桌面时窗口隐藏（只有图标 + 时钟控件）" \
      "[ \"\$(python3 count_pixels.py '${PPM%.ppm}-before.ppm' 544 154 996 426 236 238 242)\" -lt 5 ]"
check "控件：桌面时钟小部件在（亮色时间数字）" \
      "[ \"\$(python3 count_pixels.py '${PPM%.ppm}-before.ppm' 790 24 1000 112 242 246 250)\" -gt 60 ]"
check "控件：统计小部件默认关闭（区域里没有它的文字色）" \
      "[ \"\$(python3 count_pixels.py '${PPM%.ppm}-before.ppm' 24 24 276 132 221 229 237)\" -lt 20 ]"
check "设置：点桌面 Settings 图标后窗口出现（Theme 页签 + 正文浅色）" \
      "[ \"\$(python3 count_pixels.py '$PPM' 544 154 996 426 236 238 242)\" -gt 200 ]"
check "设置：背景主题改成 ocean（左上背景像素是蓝色）" \
      "python3 check_ppm.py '$PPM' 10 100 2 31 79"
check "设置：点 Terminal 图标后终端文字变绿" \
      "[ \"\$(python3 count_pixels.py '$PPM' 30 90 520 590 51 224 102)\" -gt 200 ]"
check "控件：Widgets 页打开统计、关掉时钟（统计文字出现 / 时钟数字消失）" \
      "[ \"\$(python3 count_pixels.py '${PPM%.ppm}-widgets.ppm' 24 24 276 132 221 229 237)\" -gt 100 ] && [ \"\$(python3 count_pixels.py '${PPM%.ppm}-widgets.ppm' 790 24 1000 112 242 246 250)\" -lt 20 ]"
check "设置：reset defaults 后全部回到默认（bg/accent/term_fg/shadow/api/widgets）" \
      "grep -qE '^  bg += dark ' '$LOG' && grep -qE '^  accent += blue ' '$LOG' && grep -qE '^  term_fg += white ' '$LOG' && grep -qE '^  shadow += on ' '$LOG' && grep -qE '^  api += on ' '$LOG' && grep -qE '^  widget_clock *= *on ' '$LOG' && grep -qE '^  widget_stats *= *off ' '$LOG'"
check "设置：6 次修改（3 主题 + 2 控件 + 1 reset）被记下" \
      "grep -qE 'wm: win0=[0-9]+,[0-9]+ win1=[0-9]+,[0-9]+ visible=1 focus=0 settings=6 bg=dark' '$LOG'"
check "长按拖动：Terminal 图标吸附到 (224,304)" \
      "grep -qF 'icons=224,304;136,620;240,620;344,620' '$LOG'"
echo "=== 键盘导航（第二个 QEMU 实例：方向键切页/选行、回车切值、ESC 关窗）==="
KLOG=build/settings-keys.log
KSOCK="${TMPDIR:-/tmp}/zeroos-settingskeys-$$.sock"
KPPM="${TMPDIR:-/tmp}/zeroos-settingskeys-$$.ppm"
rm -f "$KLOG" "$KSOCK" "$KPPM"
zero_persist "$IMG"
(
    sleep 2.2
    for k in d e s k t o p; do echo "sendkey $k"; sleep 0.03; done
    echo "sendkey ret"
    sleep 3.0
    echo "sendkey right"; sleep 0.3      # Theme -> Developer
    echo "sendkey right"; sleep 0.3      # Developer -> API
    echo "sendkey right"; sleep 0.3      # API -> Widgets
    echo "sendkey down"; sleep 0.2       # 选到 24-hour clock
    echo "sendkey down"; sleep 0.2       # 选到 Time zone
    echo "sendkey down"; sleep 0.2       # 选到 Stats widget
    echo "sendkey ret"; sleep 0.6        # 打开统计控件
    echo "screendump $KPPM"
    sleep 0.5
    echo "sendkey esc"; sleep 0.5        # 关设置窗口
    echo "sendkey esc"; sleep 0.5        # 退出桌面
    for k in s e t t i n g s; do echo "sendkey $k"; sleep 0.03; done
    echo "sendkey ret"
    sleep 0.6
    echo quit
) | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -M pc -m 32 \
    -usb -device usb-tablet,bus=usb-bus.0 \
    -qmp unix:"$KSOCK",server,nowait \
    -drive format=raw,file="$IMG",index=0 \
    -serial file:"$KLOG" -display none -monitor stdio >/dev/null 2>&1 &
QPID2=$!
sleep 4.0
python3 qmp_mouse.py "$KSOCK" move 168 652 down up >/dev/null 2>&1 || true
wait "$QPID2" 2>/dev/null

check "键盘导航：方向键切页 3 次、回车切值、ESC 关窗都有记录" \
      "[ \"\$(grep -c 'wm: settings keyboard page' '$KLOG')\" -ge 3 ] && [ \"\$(grep -c 'wm: settings keyboard toggle' '$KLOG')\" -ge 1 ] && grep -qF 'desktop: closed' '$KLOG'"
check "键盘导航：回车打开了统计控件（截图里有状态面板文字）" \
      "[ -f '$KPPM' ] && [ \"\$(python3 count_pixels.py '$KPPM' 24 24 276 132 221 229 237)\" -gt 100 ]"
check "键盘导航：串口 settings 显示 widget_stats = on" \
      "grep -qE '^  widget_stats *= *on ' '$KLOG'"

echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
