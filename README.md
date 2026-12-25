# fondasi-blood

Production-shaped starter for small Blood web apps: **auth + a CRUD
example + SQLite in one static binary**. The Blood sibling of
[fondasi-rust](https://github.com/maulanashalihin/fondasi-rust) (and,
further back, fondasi Go): same boring parts wired up front — config
validation, migrations, sessions, CSRF, security headers, tests,
deploy prompts — so the app is cheap to run in year two.

Deploy footprint is one binary plus `.env` plus one SQLite file.
No Node, no asset build step, no `web/` folder to sync: CSS/JS are
embedded constants served by the binary itself.

**Architecture (FFI rewrite):** the HTTP layer is `http.Exchange` +
`WorkerLane` — the static `/health` and static assets are answered
inline by the reactor, DB routes (including the DB-ping `/healthz`)
run on a worker pool and call a thin C shim over the vendored
SQLite amalgamation (`ffi/sqlite3.c`) directly (thread-local
connections, cached prepared statements, no pool checkout). All writes
(register, sessions, todo mutations) funnel through one group-commit
writer actor: drain queued jobs → one transaction → replies after
commit. Measured on the M4 this shape is in fondasi-rust territory on
reads and ~5–9× the previous app shape on authed DB pages.

> **Crypto warning.** Upstream Blood marks `std.crypto` early
> pre-alpha and unaudited ("don't use them in production"). Password
> hashing here is textbook argon2id (RFC 9106 vector-tested), but
> treat `src/auth/password.blood` as a labeled swap point if you need audited
> crypto for a real launch.

## Quickstart

```sh
cp .env.example .env
./scripts/dev.sh dev        # or: ./scripts/dev.sh dev-bg (detached, agent-friendly)
# open http://127.0.0.1:8081 — register an account, add a todo
```

Requires the **Blood v0.0.22+** compiler with Clang 16+ (`scripts/dev.sh`
prefers `~/.blood/toolchains/v0.0.22` when installed). First `dev`
compiles the http dependency plus the vendored SQLite amalgamation
once (tens of seconds); after that it's a few seconds.

| Command | What it does |
|---|---|
| `./scripts/dev.sh dev` | check + build + serve in foreground |
| `./scripts/dev.sh dev-bg` | build + detached server, waits for `/health` |
| `./scripts/dev.sh status` | pid, URL, health, last log lines |
| `./scripts/dev.sh logs` | last 50 log lines (`--follow` to tail) |
| `./scripts/dev.sh restart` | stop + start again (rebuilds) |
| `./scripts/dev.sh stop` | graceful stop |
| `./scripts/dev.sh reset` | stop, delete dev DB, restart (migrations re-run) |
| `./scripts/dev.sh check` / `test` | `blood check` / `blood test` |
| `./scripts/dev.sh build` | release binary → `.fondasi-blood/app` |

Prefer raw `blood`? `blood check && blood test`, then
`blood build --release --opt 3 --lto full fondasi_blood.main -o fondasi-blood`,
load `.env` (`set -a; . ./.env; set +a`), run `./fondasi-blood`.

## Vibecoder guide (no coding needed)

Open this folder in your AI agent and say **"run the dev server"**. It
starts via `dev-bg` and gives you the URL. Then describe features in
plain words (*"on the todos page, add a due date"*); the agent edits,
runs `./scripts/dev.sh test`, and tells you to refresh — pages are
server-rendered, so a refresh is all it takes.

Magic sentences the agent knows:

- *"check server status"* → exactly one server, healthy?
- *"show me the logs"* → the agent reads the error for you.
- *"restart the dev server"* → fixes most weird states (rebuilds).
- *"reset the database"* → fresh schema, empty tables.
- *"run the tests"* → proof nothing broke.

**Ship it:** point your agent at `@prompts/deploy-systemd.md` and
answer its questions. Later updates: `@prompts/update-systemd.md`
(no editing needed). The server only ever receives a finished binary
(hash-verified) — nothing is built there. See *Before you go live*
below first.

## What you get

Everything below works out of the box and is covered by tests:

- **Auth**: register / login / logout. Passwords are argon2id in a
  PHC-style string (`m=65536,t=3,p=1`); verification reads the cost
  params back from the stored hash. Unknown-email logins verify
  against a dummy hash so timing does not reveal account existence.
- **Sessions**: 256-bit random token cookie (`HttpOnly`,
  `SameSite=Lax`, `Secure` in prod, 30-day `Max-Age`). Only the
  SHA-256 of the token is stored (DB, `sessions` table); logout
  deletes the row, so it takes effect immediately.
- **Example CRUD**: per-user todos, server-rendered with plain forms
  that work without JavaScript. With JS enabled, `data-enhance`
  forms submit via fetch and swap only `#todo-list` (the server
  branches on the `HX-Request` header — real HTMX can be dropped in
  later and speaks the same protocol). Titles are escaped by
  `http.HtmlBuf`; ownership is scoped in SQL, so another user's todo
  is a 404 by construction.
- **CSRF**: double-submit cookie (`fondasi_csrf` cookie vs hidden
  `csrf_token` field), enforced when `APP_ENV=prod`, skipped in dev
  (fondasi parity), covered by the prod path in code review.
- **Rate limiting**: fixed-window 30 auth attempts/minute in the app
  layer — deliberately global for one process; swap the store when
  scaling out.
- **Security headers**: CSP, `nosniff`, frame denial, referrer
  policy, HSTS in prod.
- **Config**: validated once at boot from env (fail-fast, all
  problems printed). Prod refuses a localhost `BASE_URL`.
- **Migrations**: embedded `Migration` constants applied
  forward-only at startup (each in its own transaction) with SHA-256
  checksum tracking in `schema_migrations`.
- **Tests**: `blood test` drives the real handlers + a real temp-file
  SQLite database through `http.call` on the test App layer (shared
  dispatch with production, real group-commit writer forked in-test):
  password round-trip, legacy-cost hash verification, home/health/static,
  register→CRUD→logout, wrong-password login.

## Configuration

| Variable | Default | Notes |
|---|---|---|
| `PORT` | `8081` | listen port (1–65535) |
| `DB_PATH` | `./data/app.db` | SQLite file; parent dirs are created |
| `BASE_URL` | `http://localhost:8081` | must be http(s); localhost refused in prod |
| `APP_ENV` | `dev` | `prod` enables CSRF + Secure cookies + HSTS |
| `WORKERS` | `16` | Worker-pool size for DB routes (1–1024, clamped to host limit). More = deeper write batches, more read contention |

## Structure

```
package.blood       manifest (src: "src" points at the sources below)
src/                all Blood sources, one namespace (fondasi_blood);
                    folders are for humans — Blood modules are namespaces
├── main.blood      entry: load_config → Open(db) → init_db → serve
├── config.blood    env read once, validated, fail-fast
├── util.blood      now_ms, constant-time equality, substring search
├── validate.blood  form-shape checks (valid_email/password/title)
├── assets.blood    APP_CSS / APP_JS embedded constants
├── handler/
│   ├── router.blood  FondasiRoutes (Exchange) + FondasiWorker (WorkerHandler) + FondasiAppTest: the single route registry + thin dispatch + auth rate limit
│   ├── home.blood    / + /health + /healthz (DB ping) + /static/*
│   ├── auth.blood    /login, /register, /logout handlers
│   └── todos.blood   /todos* handlers (page, create, toggle, delete)
├── db/
│   ├── ffi.blood         shareable Shim extern service (all SQLite C ops) + DbError
│   ├── migrations.blood  MIGRATION_1..N constants + all_migrations() + init_db() (checksum-tracked)
│   ├── users.blood       users reads via Shim (find by email)
│   ├── sessions.blood    session reads via Shim (resolve by token hash)
│   ├── todos.blood       todo reads via Shim (owner-scoped list/find)
│   └── writer.blood      group-commit writer actor + WriteJob + send helpers (all writes)
├── ffi/                  vendored SQLite 3.50.4 amalgamation (sqlite3.c/h) + shim.c — see ffi/README.md
├── auth/
│   ├── password.blood    argon2id hashing/verification (PHC string)
│   └── token.blood       token gen/hash, start/current session
├── middleware/
│   ├── cookies.blood     Set-Cookie formatting + cookie names
│   ├── csrf.blood        double-submit CSRF token + check
│   ├── flash.blood       one-shot flash cookie
│   ├── headers.blood     security response headers
│   └── form.blood        form parsing + partial-request detection
├── templates/
│   ├── layout.blood      guest/auth/app shells + brand mark + icons
│   └── pages.blood       home, auth pages, todos page/fragment, error (HtmlBuf → SafeHtml)
└── app_tests.blood http.call end-to-end suite
justfile            thin wrapper over scripts/dev.sh
scripts/dev.sh      dev lifecycle (dev-bg/status/logs/stop/reset/…)
prompts/            deploy-systemd.md, update-systemd.md
```

Blood has no `include_str!` and no template files, so migrations are
string constants and pages are builder functions — that is the
Blood-native shape of the fondasi pattern, not a compromise.

## Adding a feature

Same steps every time (example: posts):

1. **DB**: add `MIGRATION_N` in `src/db/migrations.blood` + register
   it in `all_migrations()`. Never edit an applied migration.
2. **Queries**: typed functions in the domain file under `src/db/`
   (`src/db/todos.blood` style) using `sql"..."` with
   `@derive(sql.Row)` structs. One function per query,
   owner-scoping in SQL.
3. **Page**: fragment/page functions in `src/templates/pages.blood`
   built on the shell for the audience (`layout` guest,
   `auth_layout`, `app_layout` in `src/templates/layout.blood`). User
   data only via `b.text`/`b.attr`; POST forms need the hidden
   `csrf_token` field (see `hidden_csrf`). Shape checks for fields
   being added go in `src/validate.blood`.
4. **Route**: add the handler in `src/handler/<domain>.blood`, an id
   in `FondasiApp.routes`, and a dispatch arm in
   `src/handler/router.blood`.
   GET renders the full page; enhanced
   POSTs return `todo_list_fragment`-style partials when
   `wants_partial(req)`.
5. **Tests**: extend `src/app_tests.blood` following the register →
   act → assert pattern.
6. **Verify**: `./scripts/dev.sh check && ./scripts/dev.sh test`,
   then click through it (restart the bg server to pick up changes —
   `dev-bg` rebuilds on every start).

## Before you go live

- [ ] `APP_ENV=prod` and `BASE_URL` is your real `https://` domain
      (the app refuses to boot otherwise).
- [ ] HTTPS in front (Caddy/Cloudflare): prod cookies are `Secure`.
- [ ] Read the crypto warning above. `std.crypto` is unaudited
      upstream — decide consciously whether your launch can accept
      that, or swap `src/auth/password.blood`'s two crypto functions.
- [ ] Restore drill: copy `app.db` aside, boot against the copy.
- [ ] `./scripts/dev.sh test` green on the commit you deploy.

## Not yet (deliberate v1 scope)

No password reset/email, roles/admin, OAuth, file uploads, JSON API,
Docker, or PostgreSQL variant. Each is a swap point behind the
existing shapes (mail would slot in as a `src/middleware/`-style
module; a PG template would reuse the worker-offload route plan).
The boring core — config, migrations, sessions, headers, tests,
dev/deploy lifecycle — is the part that should not be reinvented per
project.
