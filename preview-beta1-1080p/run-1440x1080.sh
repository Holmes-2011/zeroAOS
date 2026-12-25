#!/bin/bash
# 直接运行原生 1440x1080（4:3）版 beta1：不需要编译，镜像已在本目录。
# 用法：bash run-1440x1080.sh   （或 QEMU=/path/to/qemu-system-x86_64 bash run-1440x1080.sh）
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
IMG="$DIR/zeroaos-beta1-1440x1080-os-image.bin"
[ -f "$IMG" ] || { echo "缺少镜像：$IMG"; exit 1; }

QEMU="${QEMU:-$(command -v qemu-system-x86_64 2>/dev/null || command -v qemu-i386 2>/dev/null || true)}"
EXTRA=()
if [ -z "$QEMU" ] && [ -x "$HOME/Documents/Harness WorkSpace/c-dev-apps/toolchain/qemu-i386" ]; then
  QEMU="$HOME/Documents/Harness WorkSpace/c-dev-apps/toolchain/qemu-i386"
  export DYLD_FRAMEWORK_PATH="$HOME/Applications/UTM.app/Contents/Frameworks"
  [ -d "$HOME/Applications/UTM.app/Contents/Resources/qemu" ] && EXTRA=(-L "$HOME/Applications/UTM.app/Contents/Resources/qemu")
fi
[ -n "$QEMU" ] || { echo "找不到 QEMU：请安装 qemu-system-x86_64，或用 QEMU=... 指定路径"; exit 1; }

exec "$QEMU" -M pc -cpu Skylake-Client -m 128 -vga std "${EXTRA[@]}" \
  -drive format=raw,file="$IMG" "$@"
