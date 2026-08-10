#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────
# llm_tunnel.sh — 建 AutoDL 自建 LLM 服务的 SSH 隧道
#
# 背景：M5 起 car_ai 的云端兜底指向自建 vLLM 服务
#   （Qwen2.5-7B-W4A16 @ AutoDL RTX 3080，conf/car_ai.conf [api] url
#    = http://localhost:8000/v1/chat/completions）。
#   vLLM 只监听远端 localhost:8000，本脚本用 SSH 端口转发把它
#   映射到本机 localhost:8000，car_ai 才能访问。
#
# 用法：
#   ./scripts/llm_tunnel.sh          # 建隧道（已建则跳过，幂等）
#   ./scripts/llm_tunnel.sh --stop   # 关闭隧道
#   ./scripts/llm_tunnel.sh --status # 查看隧道状态
#
# 密码来源（优先级）：
#   1. 环境变量 LLM_TUNNEL_PASS
#   2. 文件 ~/.autodl_ssh_pass（600 权限，不入 git；本机自建）
#
# 依赖：sshpass（sudo apt install sshpass）
# ─────────────────────────────────────────────────────────────

set -euo pipefail

SSH_HOST="root@region-41.seetacloud.com"
SSH_PORT="25986"
LOCAL_PORT="8000"
REMOTE_PORT="8000"

# 取密码：环境变量 > ~/.autodl_ssh_pass
if [[ -n "${LLM_TUNNEL_PASS:-}" ]]; then
    PASS="$LLM_TUNNEL_PASS"
elif [[ -f "$HOME/.autodl_ssh_pass" ]]; then
    PASS="$(cat "$HOME/.autodl_ssh_pass")"
else
    echo "[llm_tunnel] 未找到密码：设置 LLM_TUNNEL_PASS 或写入 ~/.autodl_ssh_pass（600）" >&2
    exit 1
fi

# 隧道 PID 文件（隧道是常驻进程，用 pid 文件管理）
PIDFILE="/tmp/llm_tunnel.pid"

tunnel_running() {
    [[ -f "$PIDFILE" ]] || return 1
    local pid
    pid="$(cat "$PIDFILE" 2>/dev/null || true)"
    [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null
}

port_listening() {
    # 本机 8000 已被监听（不管是不是我们起的），car_ai 就能用
    ss -ltn 2>/dev/null | awk '{print $4}' | grep -q ":${LOCAL_PORT}$"
}

stop_tunnel() {
    if [[ -f "$PIDFILE" ]]; then
        local pid
        pid="$(cat "$PIDFILE")"
        kill "$pid" 2>/dev/null || true
        rm -f "$PIDFILE"
        echo "[llm_tunnel] 隧道已关闭"
    else
        echo "[llm_tunnel] 隧道未在运行"
    fi
    exit 0
}

status_tunnel() {
    if tunnel_running; then
        echo "[llm_tunnel] 运行中 (pid $(cat "$PIDFILE"))"
    elif port_listening; then
        echo "[llm_tunnel] 本机 :$LOCAL_PORT 已被占用（外部进程），car_ai 可用"
    else
        echo "[llm_tunnel] 未运行"
    fi
    exit 0
}

# 端口被外部进程占用时不再抢（比如用户手动起的隧道）
if port_listening && ! tunnel_running; then
    echo "[llm_tunnel] 本机 :$LOCAL_PORT 已在监听，跳过（car_ai 可直接访问）"
    exit 0
fi

case "${1:-}" in
    --stop)   stop_tunnel ;;
    --status) status_tunnel ;;
    ""|--start) ;;
    *) echo "用法: $0 [--start|--stop|--status]" >&2; exit 1 ;;
esac

if tunnel_running; then
    echo "[llm_tunnel] 隧道已在运行 (pid $(cat "$PIDFILE"))"
    exit 0
fi

echo "[llm_tunnel] 建隧道 $LOCAL_PORT -> $SSH_HOST:$REMOTE_PORT ..."
# 常驻：-N 不执行远端命令，-o ServerAliveInterval 保活，失败自动重连由循环保证
nohup sshpass -p "$PASS" ssh -o StrictHostKeyChecking=no -o ServerAliveInterval=30 \
    -o ServerAliveCountMax=3 -o ExitOnForwardFailure=yes \
    -N -L "${LOCAL_PORT}:localhost:${REMOTE_PORT}" -p "$SSH_PORT" "$SSH_HOST" \
    > /tmp/llm_tunnel.log 2>&1 &
echo $! > "$PIDFILE"

# 等 3 秒确认转发成功（ExitOnForwardFailure 失败会立刻退出）
sleep 3
if port_listening; then
    echo "[llm_tunnel] 隧道就绪：curl http://localhost:8000/health 可验证"
    echo "[llm_tunnel] 日志: /tmp/llm_tunnel.log"
else
    echo "[llm_tunnel] 隧道未就绪，日志如下：" >&2
    tail -5 /tmp/llm_tunnel.log >&2 || true
    rm -f "$PIDFILE"
    exit 1
fi
