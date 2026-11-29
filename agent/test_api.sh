#!/usr/bin/env bash
# zeroAOS 管理 API 端到端测试：起 QEMU（串口 TCP）+ agent.server（HTTP），用 curl 断言各端点。
#
# 用法：
#   ./agent/test_api.sh                         # 默认镜像 versions/v0.29-gpu/build/os-image.bin
#   ./agent/test_api.sh /path/to/os-image.bin   # 指定镜像（$1）
#   ./agent/test_api.sh --image /path/to/os-image.bin
#   IMAGE=/path/to/os-image.bin ./agent/test_api.sh
#
# 环境变量：
#   IMAGE        镜像路径（$1 优先，其次 $IMAGE，最后默认 v0.29-gpu 镜像）
#   QEMU         QEMU 可执行文件
#   QEMU_BIOS    QEMU 的 -L 固件目录（存在才加 -L）
#   SERIAL_PORT  串口 TCP 端口（默认 5621；被占用时自动换一个空闲端口）
#   API_PORT     HTTP 端口（默认 8765；被占用时自动换一个空闲端口）
#   API_TOKEN    访问 /v1/* 的令牌（默认 test-token；设为空字符串则测试无鉴权模式）
#
# 镜像不存在时打印 [跳过] 并以 0 退出（不伪造结果）。
set -u

cd "$(dirname "$0")/.." || exit 1   # 仓库根目录，才能 python3 -m agent.server
REPO_ROOT="$PWD"

# UTM 装在 ~/Applications 时，QEMU 启动器需要显式 DYLD 框架路径（SIP 会清掉外层 export）
if [ ! -d /Applications/UTM.app/Contents/Frameworks ] && [ -d "$HOME/Applications/UTM.app/Contents/Frameworks" ]; then
    export DYLD_FRAMEWORK_PATH="$HOME/Applications/UTM.app/Contents/Frameworks${DYLD_FRAMEWORK_PATH:+:$DYLD_FRAMEWORK_PATH}"
fi
QEMU="${QEMU:-$HOME/Documents/Harness WorkSpace/c-dev-apps/toolchain/qemu-i386}"
QEMU_BIOS="${QEMU_BIOS:-/Applications/UTM.app/Contents/Resources/qemu}"
# 镜像路径：$1（也接受 --image PATH / --image=PATH）> $IMAGE > 默认 v0.29-gpu 镜像
case "${1:-}" in
    --image)    IMAGE_ARG="${2:-}" ;;
    --image=*)  IMAGE_ARG="${1#--image=}" ;;
    "")         IMAGE_ARG="" ;;
    *)          IMAGE_ARG="$1" ;;
esac
IMAGE="${IMAGE_ARG:-${IMAGE:-$REPO_ROOT/versions/v0.29-gpu/build/os-image.bin}}"
API_TOKEN="${API_TOKEN-test-token}"

if [ ! -f "$IMAGE" ]; then
    echo "[跳过] 镜像不存在: $IMAGE"
    echo "       用法: $0 [os-image.bin|--image os-image.bin]   或   IMAGE=/path/to/os-image.bin $0"
    exit 0
fi
if [ ! -x "$QEMU" ]; then
    echo "[失败] QEMU 不存在或不可执行: $QEMU"
    exit 1
fi

# ---------------- 选空闲端口 ----------------

port_is_free() {
    python3 -c '
import socket, sys
s = socket.socket()
try:
    s.bind(("127.0.0.1", int(sys.argv[1])))
except OSError:
    sys.exit(1)
finally:
    s.close()
' "$1" 2>/dev/null
}

pick_port() {
    python3 -c '
import socket
s = socket.socket()
s.bind(("127.0.0.1", 0))
print(s.getsockname()[1])
s.close()
'
}

SERIAL_PORT="${SERIAL_PORT:-5621}"
API_PORT="${API_PORT:-8765}"
port_is_free "$SERIAL_PORT" || SERIAL_PORT=$(pick_port)
port_is_free "$API_PORT" || API_PORT=$(pick_port)

BASE="http://127.0.0.1:$API_PORT"

TMP_DIR=$(mktemp -d "${TMPDIR:-/tmp}/zeroos-api-test.XXXXXX")
QEMU_LOG="$TMP_DIR/qemu.log"
API_LOG="$TMP_DIR/server.log"
AUDIT_FILE="$TMP_DIR/audit.jsonl"
EXPORT_FILE="$TMP_DIR/audit-export.jsonl"

PASS=0
FAIL=0
QEMU_PID=""
API_PID=""

cleanup() {
    [ -n "$API_PID" ] && kill "$API_PID" 2>/dev/null
    [ -n "$QEMU_PID" ] && kill "$QEMU_PID" 2>/dev/null
    wait 2>/dev/null
}
trap cleanup EXIT

# ---------------- 断言工具 ----------------

# check_curl 描述 断言表达式 curl 参数...（响应 JSON 解析成变量 d）
# 访问主 API（$BASE 开头）时自动带上 Authorization；鉴权相关断言直接传 curl 参数。
check_curl() {
    local desc="$1" expr="$2"; shift 2
    local body
    local -a auth=()
    local arg
    for arg in "$@"; do
        case "$arg" in
            "$BASE"*)
                if [ -n "$API_TOKEN" ]; then
                    auth=(-H "Authorization: Bearer $API_TOKEN")
                fi
                break
                ;;
        esac
    done
    if ! body=$(curl -sS --max-time 60 ${auth[@]+"${auth[@]}"} "$@" 2>&1); then
        echo "[失败] ${desc}（curl 失败：${body}）"
        FAIL=$((FAIL + 1))
        return
    fi
    if printf '%s' "$body" | python3 -c "import json,sys; d=json.load(sys.stdin); assert ($expr), d" 2>/dev/null; then
        echo "[通过] $desc"
        PASS=$((PASS + 1))
    else
        echo "[失败] $desc"
        echo "       响应: $body"
        FAIL=$((FAIL + 1))
    fi
}

# check_code 描述 期望状态码 curl 参数...
check_code() {
    local desc="$1" want="$2"; shift 2
    local code
    code=$(curl -sS -o /dev/null -w '%{http_code}' --max-time 60 "$@" 2>/dev/null)
    if [ "$code" = "$want" ]; then
        echo "[通过] ${desc}（HTTP ${code}）"
        PASS=$((PASS + 1))
    else
        echo "[失败] ${desc}（期望 HTTP ${want}，实际 ${code}）"
        FAIL=$((FAIL + 1))
    fi
}

# ---------------- 启动 QEMU 和管理 API ----------------

QEMU_ARGS=()
[ -d "$QEMU_BIOS" ] && QEMU_ARGS+=(-L "$QEMU_BIOS")

echo "== zeroAOS 管理 API 测试 =="
echo "   镜像: $IMAGE"
echo "   串口: 127.0.0.1:$SERIAL_PORT   API: $BASE"
"$QEMU" ${QEMU_ARGS[@]+"${QEMU_ARGS[@]}"} -M pc -m 64 -snapshot \
    -drive format=raw,file="$IMAGE" \
    -serial "tcp:127.0.0.1:$SERIAL_PORT,server=on,wait=on" \
    -display none -monitor none >"$QEMU_LOG" 2>&1 &
QEMU_PID=$!

SERVER_ARGS=(--port "$API_PORT" --serial-port "$SERIAL_PORT" --audit-file "$AUDIT_FILE")
# API_TOKEN 默认 test-token；设为空字符串则测试无鉴权模式
[ -n "$API_TOKEN" ] && SERVER_ARGS+=(--token "$API_TOKEN")
python3 -m agent.server "${SERVER_ARGS[@]}" >"$API_LOG" 2>&1 &
API_PID=$!

http_code() { curl -sS -o /dev/null -w '%{http_code}' --max-time 5 "$@" 2>/dev/null; }

# 等服务起来（/healthz 不需要串口，也不需要鉴权）
ready=0
for _ in $(seq 1 100); do
    if [ "$(http_code "$BASE/healthz")" = "200" ]; then
        ready=1
        break
    fi
    sleep 0.1
done
if [ "$ready" -ne 1 ]; then
    echo "[失败] 管理 API 没有起来"
    echo "---- server.log ----"; tail -20 "$API_LOG"
    echo "---- qemu.log ----";   tail -20 "$QEMU_LOG"
    exit 1
fi
if ! kill -0 "$QEMU_PID" 2>/dev/null; then
    echo "[失败] QEMU 启动失败（镜像可能正被另一个 QEMU 占用，已用 -snapshot 规避写锁）"
    echo "---- qemu.log ----"; tail -20 "$QEMU_LOG"
    exit 1
fi

# ---------------- 断言：基础端点 ----------------

check_curl "/healthz 返回 {ok:true}" 'd["ok"] is True' "$BASE/healthz"

check_curl "/v1/status 返回内核/开发者模式/uptime/工具数" \
    'd["kernel"].startswith("v0.") and isinstance(d["devmode"], int) and isinstance(d["uptime_ms"], int) and isinstance(d["tools"], int) and d["tools"] > 0' \
    "$BASE/v1/status"

check_curl "/v1/tools 含只读工具 get_uptime" \
    'any(t["name"] == "get_uptime" and t["level"] == "readonly" for t in d["tools"]) and len(d["tools"]) >= 5' \
    "$BASE/v1/tools"

check_curl "POST /v1/call get_uptime 执行成功" \
    'd["outcome"] == "ok" and "uptime_ms=" in d["output"]' \
    -X POST -H "Content-Type: application/json" -d '{"name":"get_uptime","args":""}' "$BASE/v1/call"

check_curl "POST /v1/call clear_events 默认被 API 拒绝（destructive）" \
    'd["outcome"] == "denied_by_api" and "destructive" in d["output"]' \
    -X POST -H "Content-Type: application/json" -d '{"name":"clear_events","args":""}' "$BASE/v1/call"

check_curl "POST /v1/agent scripted plan 跑通并调用工具" \
    'd["text"] == "agent-ok" and len(d["steps"]) == 1 and d["steps"][0]["tool"] == "get_uptime" and d["steps"][0]["outcome"] == "ok" and "uptime_ms=" in d["steps"][0]["output"]' \
    -X POST -H "Content-Type: application/json" \
    -d '{"task":"看看系统运行了多久","backend":"scripted","plan":[{"tool":"get_uptime"},{"final":"agent-ok"}]}' \
    "$BASE/v1/agent"

# ---------------- 断言：审计 ----------------

check_curl "/v1/audit 里有刚才的调用记录" \
    'len(d["entries"]) >= 3 and any(e["name"] == "get_uptime" and e["outcome"] == "ok" for e in d["entries"]) and all(set(e) == {"time", "name", "args", "outcome"} for e in d["entries"])' \
    "$BASE/v1/audit?limit=50"

check_curl "/v1/audit?file=... 把审计追加成 JSONL" \
    'd["written"] > 0 and isinstance(d["file"], str)' "$BASE/v1/audit?limit=5&file=$EXPORT_FILE"

python3 - "$AUDIT_FILE" "$EXPORT_FILE" <<'PY'
import json, sys
rows = []
for path in sys.argv[1:]:
    try:
        with open(path, "r", encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if line:
                    rows.append(json.loads(line))
    except OSError:
        continue  # 文件还没创建：按空文件处理，下面的断言会给出失败
assert len(rows) >= 5, rows
assert all({"time", "name", "args", "outcome"} == set(r) for r in rows), rows
print("[通过] 审计 JSONL 文件格式正确（%d 条）" % len(rows))
PY
if [ $? -eq 0 ]; then PASS=$((PASS + 1)); else echo "[失败] 审计 JSONL 文件格式不正确"; FAIL=$((FAIL + 1)); fi

# ---------------- 断言：鉴权 / 错误格式 / CORS ----------------

# 走 http_code：故意不带令牌，验证鉴权门（API_TOKEN= 时为无鉴权模式，跳过这两条）
if [ -n "$API_TOKEN" ]; then
    check_code "无 Authorization 时 /v1/tools 返回 401" 401 "$BASE/v1/tools"
    check_code "错误 Bearer 令牌返回 401" 401 -H "Authorization: Bearer wrong-token" "$BASE/v1/status"
else
    echo "[跳过] API_TOKEN 为空，当前是无鉴权模式，跳过 401 断言"
fi
check_code "/healthz 不需要鉴权（200）" 200 "$BASE/healthz"

check_curl "POST /v1/call 缺 name 返回 400 且带 error 字段" \
    '"error" in d' -X POST -H "Content-Type: application/json" -d '{"args":""}' "$BASE/v1/call"
check_curl "请求体不是 JSON 返回 400 且带 error 字段" \
    '"error" in d' -X POST -H "Content-Type: application/json" -d 'not-json' "$BASE/v1/call"
check_code "未知路径返回 404" 404 -H "Authorization: Bearer $API_TOKEN" "$BASE/v1/nope"
check_code "GET /v1/call 方法不允许返回 405" 405 -H "Authorization: Bearer $API_TOKEN" "$BASE/v1/call"
check_code "OPTIONS 预检返回 204" 204 -X OPTIONS "$BASE/v1/status"

# CORS 头：本机绑定时应为 *
cors=$(curl -sS -D - -o /dev/null --max-time 5 -X OPTIONS "$BASE/v1/status" 2>/dev/null \
    | tr -d '\r' | awk -F': ' 'tolower($1)=="access-control-allow-origin" {print $2}')
if [ "$cors" = "*" ]; then
    echo "[通过] CORS Access-Control-Allow-Origin: *（本机绑定）"
    PASS=$((PASS + 1))
else
    echo "[失败] CORS 头缺失或不是 *（实际: ${cors:-<无>}）"
    FAIL=$((FAIL + 1))
fi

# ---------------- 汇总 ----------------

echo
echo "结果：$([ "$FAIL" -eq 0 ] && echo "全部通过（$PASS 项）" || echo "有失败（通过 $PASS 项，失败 $FAIL 项）")"
if [ "$FAIL" -ne 0 ]; then
    echo "---- server.log ----"; tail -20 "$API_LOG"
    echo "---- qemu.log ----";   tail -20 "$QEMU_LOG"
    echo "（截图/日志保留在 ${TMP_DIR}）"
    exit 1
fi
rm -rf "$TMP_DIR"
exit 0
