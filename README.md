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

- **Repo:** [github.com/maulanashalihin/fondasi-blood](https://github.com/maulanashalihin/fondasi-blood)
- **Benchmark write-up:** [fondasi.dev — fondasi-blood benchmark](https://fondasi.dev/guides/en/fondasi-blood-benchmark)
- **Language:** [Blood](https://blood-lang.org) (anomalyco/blood), pinned to v0.0.22+

**Architecture (FFI rewrite):** the HTTP layer is `http.Exchange` +
`WorkerLane` — the static `/health` and static assets are answered
inline by the reactor, DB routes (including the DB-ping `/healthz`)
run on a worker pool and call a thin C shim over the vendored
SQLite amalgamation (`ffi/sqlite3.c`) directly (thread-local
connections, cached prepared statements, no pool checkout). All writes
(register, sessions, todo mutations) funnel through one group-commit
writer actor: drain queued jobs → one transaction → replies after
commit. Lists are paginated (`PER_PAGE=10`, fondasi-rust parity) so page
weight stays bounded as data grows. Measured on the M4 under the
[fondasi.dev benchmark protocol](https://fondasi.dev/benchmarks) this
shape matches or beats fondasi-rust (ntex) on most rows — see
*Performance* below.

> **Crypto warning.** Upstream Blood marks `std.crypto` early
> pre-alpha and unaudited ("don't use them in production"). Password
> hashing here is textbook argon2id (RFC 9106 vector-tested), but
> treat `src/auth/password.blood` as a labeled swap point if you need audited
> crypto for a real launch.

## Quickstart

With the fondasi CLI (installs Blood + clones this starter):

```sh
fondasi setup --blood       # or curl -fsSL https://fondasi.dev/install.sh | sh -s -- --blood
fondasi new blood my-app
cd my-app
./scripts/dev.sh dev        # open http://127.0.0.1:8081 — register, add a todo
```

By hand:

```sh
curl -fsSLO https://github.com/anomalyco/blood/raw/HEAD/tools/install/install.sh && sh install.sh
export PATH="$HOME/.blood/bin:$PATH"
git clone https://github.com/maulanashalihin/fondasi-blood my-app && cd my-app
cp .env.example .env
./scripts/dev.sh dev        # or: ./scripts/dev.sh dev-bg (detached, agent-friendly)
# open http://127.0.0.1:8081 — register an account, add a todo
```

Requires the **Blood v0.0.22+** compiler (`fondasi setup --blood` installs
it; `scripts/dev.sh` prefers `~/.blood/toolchains/v0.0.22` when present)
plus Clang 16+ on Linux / Xcode Command Line Tools on macOS. First `dev`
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
  later and speaks the same protocol). Lists are paginated
  (`PER_PAGE=10`, `?page=N`, newest first; enhanced mutations return
  page 1) so response size stays bounded no matter how many todos a
  user accumulates. Titles are escaped by `http.HtmlBuf`; ownership
  is scoped in SQL, so another user's todo is a 404 by construction.
- **Health**: `GET /health` is a static inline `ok` (liveness, answered
  by the reactor with no DB work); `GET /healthz` runs a real
  `SELECT 1` ping on a worker and returns `503 unhealthy` if SQLite
  does not answer (readiness — byte-identical responses to
  fondasi-rust's `/healthz`).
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
  password round-trip, legacy-cost hash verification,
  home/health/healthz/static, register→CRUD→logout, wrong-password login.

## Performance

Measured December 25, 2026 on an Apple M4 (10 cores), localhost,
`wrk -t4 -c100 -d10s` per endpoint, release binaries, `APP_ENV=dev`,
fresh DBs with 100 seeded rows, login-once cookie reuse, 2 alternating
rounds — the [fondasi.dev benchmark protocol](https://fondasi.dev/benchmarks).
Writes are count-verified by row delta. Full methodology and caveats:
[fondasi-blood benchmark](https://fondasi.dev/guides/en/fondasi-blood-benchmark).

| Endpoint | fondasi-blood | fondasi-rust (ntex) |
|---|---:|---:|
| `GET /healthz` (DB ping, identical response) | 152k rps | 107k rps |
| `GET /` home | 134k rps | 97k rps |
| `GET /login` | 140k rps | 159k rps |
| `GET /todos` authed (10 rendered) | 104k rps | 65k rps |
| `POST /logout` | 136k rps | 145k rps |
| `GET /static/favicon.svg` (472B both) | 226k rps | 73k rps |
| `GET /bench/notes` (identical response) | 137k rps | 90k rps |
| `POST /bench/notes` (identical, count-verified) | ~107k/s | ~64k/s |

Read deltas, not absolutes — laptop numbers move run to run. The
`/bench/notes` rows have identical request/response semantics on both
stacks (measured via a temporary harness copy, reverted after);
HTML rows measure each starter's own templates. There is deliberately
no `/bench/notes` in this app.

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
├── main.blood      entry: load_config → init_db (Shim) → Exchange + WorkerLane serve (BoundServer + worker pool + writer fork)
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
│   ├── todos.blood       todo reads via Shim (owner-scoped paginated list/find + counts)
│   └── writer.blood      group-commit writer actor + WriteJob + send helpers (all writes)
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
ffi/                  vendored SQLite 3.50.4 amalgamation (sqlite3.c/h) + shim.c — see ffi/README.md (top level, sibling of src/)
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
   (`src/db/todos.blood` style) over the `Shim` extern service —
   prepared statements cached in `ffi/shim.c` (add one there when the
   query shape is new), one function per query, owner-scoping in SQL.
   List reads are paginated (`LIMIT/OFFSET` + a `COUNT` for totals);
   never fetch-all to render a page.
3. **Page**: fragment/page functions in `src/templates/pages.blood`
   built on the shell for the audience (`layout` guest,
   `auth_layout`, `app_layout` in `src/templates/layout.blood`). User
   data only via `b.text`/`b.attr`; POST forms need the hidden
   `csrf_token` field (see `hidden_csrf`). Shape checks for fields
   being added go in `src/validate.blood`.
4. **Route**: add the handler in `src/handler/<domain>.blood`, a fresh
   route id (unique per path — aliases need their own id) plus a
   dispatch arm in `src/handler/router.blood`, registered in **both**
   `register_app_routes` (tests) and `FondasiRoutes` (production,
   `BodyPlan.Worker` for DB routes, inline only for static/health).
   GET renders the full page; enhanced POSTs return
   `todo_list_fragment`-style partials when `wants_partial(req)`.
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
- [ ] Blood itself is pre-alpha upstream (no compatibility promise
      before 1.0): pin a v0.0.22+ toolchain and expect upgrade work.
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
