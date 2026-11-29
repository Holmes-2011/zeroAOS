#!/usr/bin/env bash
# v0.31：最小文件系统测试（同一镜像重启两次，验证文件还在）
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

BASE="${FS_IMAGE:-build/os-image.bin}"
[ -f "$BASE" ] || { echo "先 make 构建 $BASE"; exit 1; }
IMG=build/fs-test.img
LOG1=build/fs-boot1.log
LOG2=build/fs-boot2.log
rm -f "$IMG" "$LOG1" "$LOG2"
cp "$BASE" "$IMG"
# 清掉文件系统区域（LBA 400..405：超级块 / inode / 位图），保证从"未格式化"开始
python3 - "$IMG" <<'PYEOF'
import sys
f = open(sys.argv[1], "r+b")
f.seek(400 * 512)
f.write(b"\0" * (6 * 512))
f.close()
PYEOF
PASS=0; FAIL=0
check() { if eval "$2"; then echo "[通过] $1"; PASS=$((PASS+1)); else echo "[失败] $1"; FAIL=$((FAIL+1)); fi; }

type_line() {
    local s="$1" i c
    for ((i = 0; i < ${#s}; i++)); do
        c="${s:$i:1}"
        case "$c" in
            " ") echo "sendkey spc" ;;
            "_") echo "sendkey shift-minus" ;;
            "/") echo "sendkey slash" ;;
            ".") echo "sendkey dot" ;;
            [A-Z]) echo "sendkey shift-$(echo "$c" | tr 'A-Z' 'a-z')" ;;
            *)   echo "sendkey $c" ;;
        esac
        sleep 0.03
    done
    echo "sendkey ret"
    sleep 0.55
}

run_boot() {   # $1 = logfile, $2 = shell commands (newline separated)
    local log="$1"
    {
        sleep 2.2
        while IFS= read -r line; do
            [ -n "$line" ] && type_line "$line"
        done <<< "$2"
        sleep 0.4
        echo quit
    } | "$QEMU" "${EXTRA[@]+"${EXTRA[@]}"}" -M pc -m 32 \
        -drive format=raw,file="$IMG",index=0 \
        -serial file:"$log" -display none -monitor stdio >/dev/null 2>&1
}

echo "==== 第一次启动：写文件、列目录、读文件、删除 ===="
run_boot "$LOG1" "fsinfo
write hello.txt hello zeroAOS
ls
cat hello.txt
write notes.txt v0.31 filesystem test
fsinfo
cat notes.txt
rm hello.txt
ls
cat hello.txt
write notes.txt v0.31 fs persists
cat notes.txt"
grep -E "fs:|fsinfo|ok:|hello|notes|no such" "$LOG1" | head -30 || true

echo "==== 第二次启动：同一镜像，验证文件还在 ===="
run_boot "$LOG2" "ls
cat notes.txt
fsinfo"
grep -E "fs:|ok:|notes" "$LOG2" | head -20 || true

echo "----------------------------"
check "第一次启动：文件系统自动格式化并可用" "grep -qF 'fs ready (600 sectors, 32 inodes)' '$LOG1'"
check "写文件：write hello.txt 成功" "grep -qF 'ok: wrote hello.txt' '$LOG1'"
check "列目录：ls 能看到 hello.txt" "grep -qE '^hello\.txt 13$' '$LOG1'"
check "读文件：cat hello.txt 内容正确" "grep -qF 'hello zeroAOS' '$LOG1'"
check "fsinfo：有 2 个文件、块数正确" "grep -qE 'fs: blocks=594 used=[0-9]+ files=2' '$LOG1'"
check "删除：rm 后 hello.txt 不再被列出" "grep -qF 'ok: removed hello.txt' '$LOG1' && [ \"\$(grep -cE '^hello\.txt 13$' '$LOG1')\" -eq 1 ]"
check "第二次启动：notes.txt 还在（持久化）" "grep -qE '^notes\.txt ' '$LOG2'"
check "第二次启动：cat notes.txt 读到最新内容" "grep -qF 'v0.31 fs persists' '$LOG2'"
check "第二次启动：仍然是 1 个文件" "grep -qE 'fs: blocks=594 used=[0-9]+ files=1' '$LOG2'"
echo "-------------------"
echo "结果: $([ "$FAIL" -eq 0 ] && echo PASS || echo FAIL)  passed=${PASS} failed=${FAIL}"
[ "$FAIL" -eq 0 ]
