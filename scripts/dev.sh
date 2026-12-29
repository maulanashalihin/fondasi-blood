#!/usr/bin/env bash
# fondasi-blood dev lifecycle manager.
#
#   ./scripts/dev.sh dev          foreground: check + build + serve + watch-reload (Ctrl+C stops)
#   ./scripts/dev.sh dev-bg       detached: build, start in background, wait for /health
#   ./scripts/dev.sh status       is it alive? pid, port, last log lines
#   ./scripts/dev.sh logs         last 50 log lines (add --follow to tail -f)
#   ./scripts/dev.sh restart      stop + dev-bg
#   ./scripts/dev.sh stop         graceful SIGTERM, then SIGKILL
#   ./scripts/dev.sh reset        stop, delete the dev database, dev-bg (migrations re-run)
#   ./scripts/dev.sh guard        agent pre-flight: exit 1 if a managed server runs or the port is taken
#   ./scripts/dev.sh smoke        exercise anon home → register → nav → login-redirect → todos (server must be up)
#   ./scripts/dev.sh url          print the dev URL (honours .env/PORT)
#   ./scripts/dev.sh check|test   blood check / blood test
#   ./scripts/dev.sh coverage     reachability-coverage lcov (same report CI uploads to Codecov)
#   ./scripts/dev.sh build        release binary -> .fondasi-blood/app
#   ./scripts/dev.sh css          regenerate src/generated_css.blood (needs bun)
#   ./scripts/dev.sh favicon      regenerate src/generated_favicon.blood from public/favicon.svg
#
# .env is loaded automatically (parse-only; variables already set in the
# real environment win over .env, so `PORT=9999 ./scripts/dev.sh dev-bg`
# overrides the file). State lives in .fondasi-blood/ (gitignored):
# dev.pid, dev.log, the built binary.
set -euo pipefail

cd "$(dirname "$0")/.."
# The FFI rewrite needs Blood v0.0.25+ (vendored amalgamation build;
# package.lock pins http to the v0.0.25 tag);
# prefer that toolchain when installed, else fall back to PATH/default.
if [ -x "$HOME/.blood/toolchains/v0.0.26/blood" ]; then
    export PATH="$HOME/.blood/toolchains/v0.0.26:$HOME/.blood/bin:$PATH"
elif [ -x "$HOME/.blood/toolchains/v0.0.25/blood" ]; then
    export PATH="$HOME/.blood/toolchains/v0.0.25:$HOME/.blood/bin:$PATH"
elif ! command -v blood >/dev/null 2>&1; then
    export PATH="$HOME/.blood/bin:$PATH"
fi
STATE=.fondasi-blood
BIN="$STATE/app"
PIDFILE="$STATE/dev.pid"
LOG="$STATE/dev.log"

load_env() {
    # Parse-only .env loader: never executes the file, and never overrides
    # a variable that is already set in the real environment.
    [ -f .env ] || return 0
    local key val
    while IFS='=' read -r key val || [ -n "$key" ]; do
        case "$key" in ''|'#'*) continue ;; esac
        if [ -z "${!key:-}" ]; then
            case "$val" in
                \"*\") val="${val#\"}"; val="${val%\"}" ;;
                \'*\') val="${val#\'}"; val="${val%\'}" ;;
            esac
            export "$key=$val"
        fi
    done < .env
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
    [ -f "$PIDFILE" ] || return 1
    local pid cmd
    pid="$(cat "$PIDFILE")"
    case "$pid" in ''|*[!0-9]*) return 1 ;; esac
    kill -0 "$pid" 2>/dev/null || return 1
    # PID-reuse guard: the pid must still be our binary before anyone
    # trusts (or signals) it.
    cmd="$(ps -o command= -p "$pid" 2>/dev/null || true)"
    case "$cmd" in
        *".fondasi-blood/app"*) return 0 ;;
        *) return 1 ;;
    esac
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
    rm -f "$PIDFILE"
    command -v curl >/dev/null 2>&1 || { echo "dev.sh needs curl for the readiness check" >&2; exit 1; }
    if curl -fsS -m 2 "$(url)/health" >/dev/null 2>&1; then
        echo "port ${PORT:-8082} is already serving HTTP (another server?) — stop it first, or use the running one" >&2
        exit 1
    fi
    build_bin
    nohup "$BIN" >"$LOG" 2>&1 &
    echo $! >"$PIDFILE"
    local i
    for i in $(seq 1 60); do
        # Our pid must be alive first — a healthy response from a foreign
        # server on this port must never read as ready.
        pid_alive || break
        if curl -fsS "$(url)/health" >/dev/null 2>&1; then
            echo "Server ready: $(url) (pid $(cat "$PIDFILE"))"
            return 0
        fi
        sleep 0.5
    done
    echo "server did not come up; last log lines:" >&2
    tail -n 20 "$LOG" >&2 || true
    exit 1
}

case "${1:-}" in
    dev)
        load_env
        fetch_deps
        blood check
        build_bin
        mkdir -p "$STATE"
        marker="$STATE/.watch-marker"
        touch "$marker"
        "$BIN" &
        server_pid=$!
        trap 'kill "$server_pid" 2>/dev/null; wait "$server_pid" 2>/dev/null; exit 130' INT TERM
        echo "dev: watching src/ + web/assets/input.css + public/favicon.svg for changes — Ctrl+C stops (server pid $server_pid)"
        while true; do
            sleep 2
            if find src web/assets/input.css public/favicon.svg -newer "$marker" -type f 2>/dev/null | grep -q .; then
                echo "--- changes detected, rebuilding ---"
                if { [ web/assets/input.css -nt "$marker" ] || find src/templates -newer "$marker" -type f 2>/dev/null | grep -q .; } && command -v bun >/dev/null 2>&1; then
                    ./scripts/dev.sh css >/dev/null 2>&1 || echo "css regen failed — keeping the committed stylesheet" >&2
                fi
                if [ public/favicon.svg -nt "$marker" ]; then
                    ./scripts/dev.sh favicon >/dev/null 2>&1 || echo "favicon regen failed — keeping the committed favicon const" >&2
                fi
                touch "$marker"
                if build_bin; then
                    kill "$server_pid" 2>/dev/null
                    wait "$server_pid" 2>/dev/null || true
                    "$BIN" &
                    server_pid=$!
                    echo "dev: restarted (pid $server_pid)"
                else
                    echo "dev: build failed — keeping the previous server running" >&2
                fi
            fi
        done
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
        elif [ -f "$PIDFILE" ]; then
            rm -f "$PIDFILE"
            echo "not running (stale pidfile removed)"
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
    guard)
        # Agent pre-flight (fondasi-dev guard parity): fail if a managed
        # server is already running or the port serves foreign HTTP, so
        # an agent never double-starts or clobbers someone else's server.
        load_env
        if pid_alive; then
            echo "Agent dev server is already running at $(url) (pid $(cat "$PIDFILE")). Use that one, or stop it first: ./scripts/dev.sh stop" >&2
            exit 1
        fi
        rm -f "$PIDFILE"
        if curl -fsS -m 2 "$(url)/health" >/dev/null 2>&1; then
            echo "port ${PORT:-8082} is already serving HTTP (another server?). Stop it first, or use the running one." >&2
            exit 1
        fi
        echo "guard: port ${PORT:-8082} free, no managed server running"
        ;;
    smoke)
        # Exercise the running dev server end-to-end (fondasi-dev smoke
        # parity): anon home → register → signed-in home → /login bounce
        # → todos. Unique email per run; exit 1 on the first failure.
        load_env
        mkdir -p "$STATE"
        base="$(url)"
        jar="$STATE/smoke-cookies.txt"
        body="$(mktemp)"
        rm -f "$jar"
        if ! curl -fsS -m 3 "$base/health" >/dev/null 2>&1; then
            echo "smoke: server not responding at $base — start it first: ./scripts/dev.sh dev-bg" >&2
            rm -f "$body"
            exit 1
        fi
        smoke_email="agent-$(date +%s)@test.id"
        smoke_fail=0
        s=$(curl -s -o "$body" -w "%{http_code}" -c "$jar" -b "$jar" "$base/")
        if [ "$s" = 200 ] && grep -q "Ship your first" "$body"; then echo "1. anon home: $s ok"; else echo "1. anon home: FAIL ($s)"; smoke_fail=1; fi
        s=$(curl -s -o "$body" -w "%{http_code}" -c "$jar" -b "$jar" -X POST -d "email=$smoke_email&password=password123" "$base/register")
        if [ "$s" = 303 ]; then echo "2. register: $s"; else echo "2. register: FAIL ($s)"; smoke_fail=1; fi
        s=$(curl -s -o "$body" -w "%{http_code}" -b "$jar" "$base/")
        if [ "$s" = 200 ] && grep -q "$smoke_email" "$body"; then echo "3. signed-in home shows email: $s ok"; else echo "3. signed-in home shows email: FAIL ($s)"; smoke_fail=1; fi
        s=$(curl -s -o /dev/null -w "%{http_code}" -b "$jar" "$base/login")
        if [ "$s" = 303 ]; then echo "4. /login while authed: $s"; else echo "4. /login while authed: FAIL ($s)"; smoke_fail=1; fi
        s=$(curl -s -o "$body" -w "%{http_code}" -b "$jar" "$base/todos")
        if [ "$s" = 200 ] && grep -q "capture it" "$body"; then echo "5. todos: $s ok"; else echo "5. todos: FAIL ($s)"; smoke_fail=1; fi
        rm -f "$jar" "$body"
        exit "$smoke_fail"
        ;;
    url)
        load_env
        url
        ;;
    check) fetch_deps; blood check ;;
    test) fetch_deps; blood test ;;
    coverage) python3 scripts/coverage_lcov.py lcov.info ;;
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
    favicon)
        # Embed public/favicon.svg (single-source favicon artwork)
        # into the committed FAVICON_SVG const. No toolchain needed.
        python3 scripts/gen_favicon_blood.py public/favicon.svg src/generated_favicon.blood
        ;;
    *)
        echo "usage: scripts/dev.sh dev|dev-bg|status|logs|restart|stop|reset|guard|smoke|url|check|test|coverage|build|css|favicon" >&2
        exit 2
        ;;
esac
