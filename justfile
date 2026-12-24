# fondasi-blood dev lifecycle — thin wrapper over scripts/dev.sh
# (fondasi-rust's justfile pattern). Without just, run
# `bash scripts/dev.sh <cmd>` directly. Needs bash; on Windows use
# Git Bash or WSL2.

dev:
    bash scripts/dev.sh dev

dev-bg:
    bash scripts/dev.sh dev-bg

status:
    bash scripts/dev.sh status

logs:
    bash scripts/dev.sh logs

logs-follow:
    bash scripts/dev.sh logs --follow

stop:
    bash scripts/dev.sh stop

restart:
    bash scripts/dev.sh restart

reset:
    bash scripts/dev.sh reset

check:
    bash scripts/dev.sh check

test:
    bash scripts/dev.sh test

build:
    bash scripts/dev.sh build
