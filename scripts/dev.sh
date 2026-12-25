#!/usr/bin/env bash
# fondasi-blood dev lifecycle manager.
#
#   ./scripts/dev.sh dev          foreground: check + build + serve (Ctrl+C stops)
#   ./scripts/dev.sh dev-bg       detached: build, start in background, wait for /health
#   ./scripts/dev.sh status       is it alive? pid, port, last log lines
#   ./scripts/dev.sh logs         last 50 log lines (add --follow to tail -f)
#   ./scripts/dev.sh restart      stop + dev-bg
#   ./scripts/dev.sh stop         graceful SIGTERM, then SIGKILL
#   ./scripts/dev.sh reset        stop, delete the dev database, dev-bg (migrations re-run)
#   ./scripts/dev.sh check|test   blood check / blood test
#   ./scripts/dev.sh build        release binary -> .fondasi-blood/app
#   ./scripts/dev.sh css          regenerate src/generated_css.blood (needs bun)
#
# .env is loaded automatically (real environment wins). State lives in
# .fondasi-blood/ (gitignored): dev.pid, dev.log, the built binary.
set -euo pipefail

cd "$(dirname "$0")/.."
# The FFI rewrite needs Blood v0.0.23+ (vendored amalgamation build;
# package.lock pins http to the v0.0.23 tag);
# prefer that toolchain when installed, else fall back to PATH/default.
if [ -x "$HOME/.blood/toolchains/v0.0.23/blood" ]; then
    export PATH="$HOME/.blood/toolchains/v0.0.23:$HOME/.blood/bin:$PATH"
elif ! command -v blood >/dev/null 2>&1; then
    export PATH="$HOME/.blood/bin:$PATH"
fi
STATE=.fondasi-blood
BIN="$STATE/app"
PIDFILE="$STATE/dev.pid"
LOG="$STATE/dev.log"

load_env() {
    if [ -f .env ]; then
        set -a
        # shellcheck disable=SC1091
        . ./.env
        set +a
    fi
}

url() { echo "http://127.0.0.1:${PORT:-8082}"; }

fetch_deps() {
    # Fresh clones need the http dependency materialized in the local
    # Blood store first (`blood check` refuses an unfetched lock edge).
    if ! blood pkg fetch >/dev/null 2>&1; then
        blood pkg fetch
    fi
}

build_bin() {
    mkdir -p "$STATE"
    fetch_deps
    blood build --release --opt 3 --lto full fondasi_blood.main -o "$BIN"
}

pid_alive() {
    [ -f "$PIDFILE" ] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null
}

stop_server() {
    if pid_alive; then
        local pid
        pid="$(cat "$PIDFILE")"
        kill "$pid" 2>/dev/null || true
        for _ in 1 2 3 4 5 6 7 8 9 10; do
            kill -0 "$pid" 2>/dev/null || break
            sleep 0.3
        done
        kill -9 "$pid" 2>/dev/null || true
        echo "stopped (pid $pid)"
    fi
    rm -f "$PIDFILE"
}

start_bg() {
    mkdir -p "$STATE"
    if pid_alive; then
        echo "already running (pid $(cat "$PIDFILE")) — use restart" >&2
        exit 1
    fi
    build_bin
    nohup "$BIN" >"$LOG" 2>&1 &
    echo $! >"$PIDFILE"
    local i
    for i in $(seq 1 60); do
        if curl -fsS "$(url)/health" >/dev/null 2>&1; then
            echo "Server ready: $(url) (pid $(cat "$PIDFILE"))"
            return 0
        fi
        pid_alive || break
        sleep 0.5
    done
    echo "server did not come up; last log lines:" >&2
    tail -n 20 "$LOG" >&2 || true
    exit 1
}

case "${1:-}" in
    dev)
        load_env
        blood check
        build_bin
        exec "$BIN"
        ;;
    dev-bg)
        load_env
        start_bg
        ;;
    status)
        load_env
        if pid_alive; then
            echo "running pid=$(cat "$PIDFILE") url=$(url)"
            if curl -fsS "$(url)/health" >/dev/null 2>&1; then
                echo "health: ok"
            else
                echo "health: not responding yet"
            fi
        else
            echo "not running"
        fi
        [ -f "$LOG" ] && tail -n 3 "$LOG"
        ;;
    logs)
        mkdir -p "$STATE" && touch "$LOG"
        if [ "${2:-}" = "--follow" ]; then
            tail -f "$LOG"
        else
            tail -n 50 "$LOG"
        fi
        ;;
    restart)
        load_env
        stop_server
        start_bg
        ;;
    stop)
        stop_server
        ;;
    reset)
        load_env
        stop_server
        if [ "${DB_PATH:-./data/app.db}" != ":memory:" ]; then
            rm -f "${DB_PATH}" "${DB_PATH}-shm" "${DB_PATH}-wal"
            echo "deleted ${DB_PATH} (migrations will re-run)"
        fi
        start_bg
        ;;
    check) fetch_deps; blood check ;;
    test) fetch_deps; blood test ;;
    build) build_bin ;;
    css)
        # Tailwind v4 compile (web/assets/input.css, beUI tokens) into the
        # committed APP_CSS const. Needs bun; without it the committed
        # src/generated_css.blood is used as-is for every other command.
        if ! command -v bun >/dev/null 2>&1; then
            echo "dev.sh css needs bun (https://bun.sh) — install it, or keep using the committed src/generated_css.blood" >&2
            exit 1
        fi
        mkdir -p "$STATE"
        (cd web/assets && bun install --frozen-lockfile >/dev/null && ./node_modules/.bin/tailwindcss -i input.css -o "../../$STATE/app.css" --minify)
        python3 scripts/gen_css_blood.py "$STATE/app.css" src/generated_css.blood
        ;;
    *)
        echo "usage: scripts/dev.sh dev|dev-bg|status|logs|restart|stop|reset|check|test|build|css" >&2
        exit 2
        ;;
esac
