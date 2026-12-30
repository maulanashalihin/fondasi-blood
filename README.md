<p align="center">
  <img src="public/favicon.svg" width="128" alt="fondasi-blood logo">
</p>

# fondasi-blood

[![CI](https://github.com/maulanashalihin/fondasi-blood/actions/workflows/ci.yml/badge.svg)](https://github.com/maulanashalihin/fondasi-blood/actions)
[![Coverage](https://codecov.io/gh/maulanashalihin/fondasi-blood/graph/badge.svg)](https://codecov.io/gh/maulanashalihin/fondasi-blood)
[![Blood](https://img.shields.io/badge/blood-0.0.25%2B-red)](https://blood-lang.org)
[![SQLite](https://img.shields.io/badge/SQLite-3.55.0-003B57?logo=sqlite)](https://www.sqlite.org)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)
[![BloodPkg](https://bloodpkg.org/badge/maulanashalihin/fondasi-blood.svg)](https://bloodpkg.org/pkg/maulanashalihin/fondasi-blood/)

Production starter for small Blood web apps: auth (password + Google)
+ CRUD + SQLite in one static binary, one file. Blood sibling of
[fondasi-rust](https://github.com/maulanashalihin/fondasi-rust) —
`http.Exchange + WorkerLane + FFI SQLite shim (vendored amalgamation,
no system libs) + html.Buffer templates + argon2id`, HTMX partials +
Alpine shell (CDN, SRI-pinned), Tailwind v4 over beUI tokens compiled
to a fingerprinted embedded stylesheet.

**Deploy with prompts your AI agent follows.**
Finished binary built at home, hash-verified upload, swap keeping
`server.prev` for instant rollback. No toolchain on the server.

> **Safe for non-coders:** you never touch code — describe features in
> words and your AI agent builds, tests, and deploys them. Start here:
> [vibecoder guide](#vibecoder-guide-no-coding-needed).

> **Read the crypto warning** below before shipping: upstream Blood
> marks `std.crypto` pre-alpha and unaudited. Password hashing here is
> textbook argon2id (RFC 9106 vector-tested) behind a labelled swap
> point.

## first time here? read this first

- **Want an app without coding?** Skip to the
  [vibecoder guide](#vibecoder-guide-no-coding-needed). You only talk,
  the agent does the rest.
- **Want to code / evaluate?** Read [why fondasi?](#why-fondasi) (2 min),
  then [quickstart](#quickstart) to run it locally.
- **Coming from fondasi-rust?** Jump to
  [stack](#stack) and the [scorecard](#starter-scorecard-dec-2026) —
  same flows, different language tradeoffs.
- **Ready to ship?** Jump to [deploy](#deploy).

## why fondasi?

Most templates get you a pretty homepage fast, then leave auth,
security, tests, and maintenance to you. Fondasi does those boring
parts up front, so the app is still cheap, secure, and easy to run
in year two.

- **One binary, one file.** No Node, no npm, no managed-database
  bill. The app is a single ~3.9MB binary; the database is a single
  SQLite file. A $6 VPS runs it comfortably, and backup is copying
  one file.
- **Safe out of the box.** argon2id passwords, CSRF on every form in
  prod, rate-limited auth, security headers, HttpOnly sessions — the
  checklist items most starters leave as TODO are done *and covered
  by tests*.
- **Refactor with the checker watching.** Blood's ownership checker
  resolves every service call (`needs { Shim, ... }`) at compile
  time, templates escape by construction (`html.Buffer` → `html.Html`),
  and SQL is typed shim calls — breaks surface at `blood check`,
  not in front of your users.
- **Built for AI agents — and the humans prompting them.** `AGENTS.md`
  encodes every convention (routes, pagination, tests, CSRF), and
  `prompts/` ships your VPS while you watch. Describe features in
  words; guardrails are code, not wishes.
- **Boring operations.** `blood check` + `blood test` green means
  shippable. One process, one file, `journalctl` — nothing to learn
  when it breaks at 2 AM.

## quickstart

**Option A — installer (recommended):**

macOS & Linux:

```sh
curl -fsSL https://fondasi.dev/install.sh | sh -s -- --blood
fondasi new blood my-app
# open my-app in your AI agent and say "run the dev server"
# or run it yourself: cd my-app && ./scripts/dev.sh dev   # → http://localhost:8082
```

Windows (PowerShell; Blood itself is experimental upstream):

```powershell
powershell -ExecutionPolicy Bypass -c "irm https://fondasi.dev/install.ps1 | iex"
```

then install Blood per the [upstream setup instructions](https://blood-lang.org)
and verify with `fondasi setup --blood` — on Windows it checks for an
existing install instead of installing one itself. Create the app with
`fondasi new blood my-app` as above, then run the dev server from
**Git Bash** (the `dev.sh` lifecycle manager is a bash script):
`cd my-app; ./scripts/dev.sh dev`. No Git Bash? Use WSL2 instead —
`wsl --install -d Ubuntu`, then run the macOS & Linux one-liner inside
Ubuntu, where the Linux toolchain installs natively and localhost
ports forward.

One command installs the `fondasi` helper plus the pinned Blood
v0.0.25 toolchain via the official installer (`~/.blood/bin`; Windows:
verifies an existing install). Refresh later with
`fondasi setup --blood`; verify anytime with `fondasi doctor`.

<details>
<summary>What the installer does (and if something fails)</summary>

- Installs only what's missing: Blood (official installer, into
  `~/.blood`; on Windows it installs nothing — see above), nothing
  else — there is no scaffolder binary to compile;
  `fondasi new blood` clones this starter and strips `.git`.
- Needs `curl` + `git` already present (on Windows, Git for Windows
  provides both via Git Bash). Blood itself needs Clang 16+ on
  Linux / Xcode Command Line Tools on macOS; on Windows follow the
  upstream setup instructions — support there is experimental.
- `command not found` after install? Open a new terminal so
  `~/.local/bin` and `~/.blood/bin` land on your `PATH`, or export
  `PATH="$HOME/.blood/bin:$PATH"` manually.
- Already have Blood? Any v0.0.25+ in `PATH` passes setup; an older
  (or missing) one gets the pinned v0.0.25 installed alongside it via
  the official installer (toolchains are additive — nothing is
  overwritten). An existing `~/.blood/toolchains/v0.0.25` also
  satisfies the check. On Windows setup only verifies — it never
  installs Blood itself.
</details>

**Option B — GitHub template:** click **Use this template**, clone your
copy, then:

```sh
cp .env.example .env
./scripts/dev.sh dev   # → http://localhost:8082
```

Use this template (not a plain `git clone`) when the code is yours to
keep: you get your own repo with no fork relationship, ready to push —
and the deploy flow assumes exactly that (your repo on GitHub,
`deploy.env` pointing at your server).

Just looking around (no GitHub account, no new repo)? This is enough to
read, run, and test:

```sh
git clone https://github.com/maulanashalihin/fondasi-blood.git
cd fondasi-blood && cp .env.example .env && ./scripts/dev.sh dev
```

### what to install (one-time)

- Blood v0.0.25+ — `fondasi setup --blood`, or the official installer:
  `curl -fsSLO https://github.com/anomalyco/blood/raw/HEAD/tools/install/install.sh && sh install.sh`
  (`scripts/dev.sh` prefers `~/.blood/toolchains/v0.0.25` when present)
- git (`git --version`)
- Clang 16+ (Linux) / Xcode Command Line Tools (macOS) — the SQLite
  amalgamation and Blood programs compile with Clang

First `dev` compiles the http dependency plus the vendored SQLite
amalgamation once (tens of seconds); after that it's a few seconds.

## vibecoder guide (no coding needed)

You never need to touch code or servers. Your AI agent does everything.

### 1. Develop locally

One-time setup: install the tools in
[what to install](#what-to-install-one-time), then open this folder in your
AI agent and say **"run the dev server"**. The agent starts it
(`dev-bg`, detached) and gives you the URL (usually
http://localhost:8082) — keep that tab open.

The daily loop:

1. Describe what you want in plain words, naming the page
   (e.g. *"on the todos page, add a due date under each task"*).
2. The agent implements it, runs `./scripts/dev.sh test`, and tells
   you to refresh. Pages are server-rendered — a refresh is all it
   takes.
3. Click through it. If something looks wrong, just describe what you
   see (or paste any error text) — never open code files yourself.

Magic sentences when stuck (the agent knows these):

- *"check server status"* — is exactly one server running?
- *"show me the logs"* — the agent reads the error for you.
- *"restart the dev server"* — fixes most weird states (rebuilds).
- *"reset the database"* — wipes local data and starts fresh
  (migrations re-run).
- *"run the tests"* — proves nothing broke before you continue.

Notes: never run two dev servers at once; if the agent says the port
is taken, tell it to stop the other one first.

### 2. Bring your own design

Don't like the default look? Every page renders through one of three
shells in `src/templates/layout.blood` (`layout` guest, `auth_layout`,
`app_layout`) — swapping a shell re-skins its pages at once. Bring any
sample (your own `index.html` works), paste it to your agent, and say:

> *"Apply this file as the new shell. Keep every page working exactly
> as before — only the look changes."*

What the agent must preserve (remind it if needed):

- The `<meta name="csrf-token">` and the flash toast stack must survive the swap.
- The nav must stay auth-aware (log in / get started when logged out;
  account links + logout when signed in) — never a static nav.
- Styles are Tailwind v4 utilities over the beUI semantic tokens: edit
  `web/assets/input.css`, then run `./scripts/dev.sh css` (regenerates
  the committed `src/generated_css.blood`; CI drift-checks it). No
  palette literals outside the token definitions. Behavior JS lives
  in `APP_JS`/`THEME_JS` (`src/assets.blood`); the favicon artwork is
  `public/favicon.svg`, embedded by `./scripts/dev.sh favicon`.
- Forms use HTMX (`hx-post` into `#list`); Alpine drives the shell
  (drawer, toasts, dropdowns). The pre-paint theme boot is an external
  fingerprinted script — CSP allows the CDN scripts plus
  `'unsafe-eval'` (for Alpine) and no inline handlers
  (`middleware/headers.blood`).
- React/Vue/Svelte samples **cannot** be pasted as-is — ask for the
  *look* to be rebuilt as Blood `html.Buffer` builders instead. Check the
  sample's license first (avoid paid kits).

### 3. Ship it

1. Pick the deploy prompt (`prompts/deploy-systemd.md`), fill its 4
   placeholders (app name, server, domain-or-`none`, port).
2. Point your agent at the file (`@prompts/deploy-systemd.md` in terminal, or paste its contents in web chat) and answer its questions.
3. Every time you push new code, do the same with `prompts/update-systemd.md` — no editing, no placeholders.

Stay safe:

- Only ever paste API keys to **your own** agent — never into public
  chats, issues, or demos. Keys live in `deploy.env` (gitignored) and
  on the server, nowhere else.
- Never ask the agent to disable login, auth, or CSRF "just to test" —
  the app refuses prod without a real `BASE_URL` on purpose.
- Never edit files directly on the server — always update via the
  update prompt (it backs up first).
- If something breaks, send the agent the error text plus the logs
  (`journalctl -u <app> -e`) — don't guess-fix.
- Before inviting real users, complete [Before you go live](#before-you-go-live).

## what you get

Everything below works out of the box and is covered by tests:

- Auth: register / login / logout, plus Google OAuth when
  `GOOGLE_CLIENT_ID`/`GOOGLE_CLIENT_SECRET` are set (button hidden
  when unset). Passwords are argon2id in a PHC-style string
  (`m=65536,t=3,p=1`); verification reads the cost params back from
  the stored hash, so raising constants keeps old hashes verifiable.
  Unknown-email logins verify against a dummy hash so timing does
  not reveal account existence. Remember-me, safe-`next` redirects,
  and duplicate-register anti-enumeration included.
- Sessions: 256-bit random token cookie (`HttpOnly`, `SameSite=Lax`,
  `Secure` in prod). Lifetimes: plain login 24h, remember-me 90 days,
  register/Google auto-login 30 days (cookie `Max-Age` follows the
  session row). Only the SHA-256 of the token is stored (DB,
  `sessions` table); logout deletes the row, so it takes effect
  immediately. Password change revokes every other session.
- Example CRUD: per-user todos, server-rendered with plain forms that
  work without JavaScript. With JS enabled the same forms are native
  HTMX (`hx-post` into `#list`, SRI-pinned CDN build, same as
  fondasi-rust) and the server answers enhanced requests with the
  swapped fragment (`HX-Request` branching). Lists are paginated
  (`PER_PAGE=10`, `?page=N`, newest first; enhanced mutations return
  page 1) so response size stays bounded as data grows. Titles are
  escaped by `html.Buffer`; ownership is scoped in SQL, so another
  user's todo is a 404 by construction.
- Settings & admin: profile (display name + password change),
  admin user overview (role/verified badges), and named API-key
  management (raw key shown once, suffix-only list, revoke).
- Machine API & device flow: Bearer-token JSON API for todos/notes
  (same shapes and error texts as fondasi-rust), RFC 8628 device
  login (`/device` approval page, one-poll token pickup), and an
  SSE `/events` health stream. Machine routes are gated by tokens,
  not cookies/CSRF.
- Public files: hand-placed files under `public/` are served at
  `/public/<path>` (1-day cache; version filenames to bust it) —
  the one part of the app read from disk instead of embedded.
- Health: `GET /health` is a static inline `ok` (liveness, answered
  by the reactor with no DB work); `GET /healthz` runs a real
  `SELECT 1` ping on a worker and returns `503 unhealthy` if SQLite
  does not answer (readiness — byte-identical responses to
  fondasi-rust's `/healthz`).
- CSRF: double-submit cookie (`fondasi_csrf` cookie vs hidden
  `csrf_token` field), enforced when `APP_ENV=prod`, skipped in dev
  (fondasi parity).
- Rate limiting: fixed-window 30 auth attempts/minute in the app
  layer — deliberately global for one process; swap the store when
  scaling out.
- Security headers: CSP, `nosniff`, frame denial, referrer policy,
  HSTS in prod.
- Config: validated once at boot from env (fail-fast, all problems
  printed). Prod refuses a localhost `BASE_URL`.
- Migrations: embedded `Migration` constants applied forward-only at
  startup (each in its own transaction) with SHA-256 checksum
  tracking in `schema_migrations`.
- Tested: 74 tests — colocated unit tests at the bottom of the
  module they exercise (passwords, validation, JSON extraction,
  page builders, Google profile/URL parsing), direct-DB tests, and
  `http.call` end-to-end suites per handler area over a real
  temp-file SQLite database through the test App layer (shared
  dispatch with production, real group-commit writer forked
  in-test). Linux CI runs CSS+favicon drift, `blood check`,
  `blood test`, and a hard coverage gate (a new function no test
  reaches fails the build) plus a Codecov report: Blood has no
  coverage instrumentation, so the badge shows reachability
  coverage (does the suite exercise each function at all — see
  `scripts/coverage_lcov.py`), not instrumented line execution.

Not in v1 (deliberate scope): password reset/email, file uploads,
Docker, or PostgreSQL variant — see
[Not yet](#not-yet-deliberate-v1-scope).

## stack

Same fondasi DX and auth flows as fondasi-rust, rebuilt on Blood:

| fondasi-rust | fondasi-blood |
|---|---|
| ntex 4 (tokio backend) | Blood `http.Exchange` + `WorkerLane` (reactor-inline static, worker pool for DB routes) |
| rusqlite (bundled) + per-worker read connections + single-writer group commit | FFI shim over vendored SQLite 3.55.0 amalgamation: thread-local connections, cached prepared statements, single group-commit writer actor |
| askama (compiled, type-checked) | `html.Buffer` builders → `html.Html` (escaped by construction) |
| argon2 (RustCrypto, same PHC `$argon2id$v=19$m=65536,t=3,p=1`) | Blood `std.crypto` argon2id, same PHC params (swap point — upstream crypto is unaudited) |
| Double-Submit-Cookie middleware (on, except `APP_ENV=dev`) | Same double-submit semantics (`fondasi_csrf` cookie vs field) |
| session cookie | Same `fondasi_session` semantics (HttpOnly, SameSite=Lax, Secure iff prod) |
| rusqlite_migration (embedded `.sql`) | Embedded `Migration` consts, SHA-256 checksum-tracked, forward-only |
| Tailwind CLI + esbuild, hashed manifest | Tailwind CLI via `dev.sh css` (beUI tokens), output embedded as a fingerprinted constant — no runtime asset folder |

DB layer follows the same pattern as its siblings (typed functions
over raw SQL, one file per domain) — no ORM, no codegen. Blood's
checker is the compile-time boundary: every DB function declares
`needs { Shim }`, handlers declare the services they may touch, and
`blood check` refuses the rest.

## starter scorecard (Dec 2026)

Same box (Apple M4), same protocol — full table under
[Performance](#performance) and on
[fondasi.dev](https://fondasi.dev/guides/en/fondasi-blood-benchmark):

| criterion | fondasi-go | fondasi-rust | fondasi-blood | edge |
|---|---|---|---|---|
| Correctness & security | argon2id, CSRF/ratelimit/headers, auth E2E tested, CI green | same checklist, auth E2E tested, `cargo audit` in CI, CI green | same checklist (CSRF prod-only like Rust), auth E2E tested, CI green | Tie (Blood crypto is the labelled caveat) |
| DX | `make dev-bg/status/logs`, air reload, scaffolder | `just dev-bg/status/logs`, watch reload, scaffolder | `./scripts/dev.sh dev-bg/status/logs`, agent-driven loop, `fondasi new blood` scaffolder | Tie |
| Operability | local build + hash-verified upload, 0.27s swap measured | local build + hash-verified upload, 0.27s swap + `server.prev` live-tested | local release build + hash-verified upload via prompt, `server.prev` rollback in prompt | Tie |
| Frontend | templ + HTMX partials, hashed manifest | askama + HTMX partials, hashed manifest | html.Buffer + HTMX/Alpine shell (CDN, SRI-pinned), Tailwind v4 + beUI tokens (compiled, committed), content-fingerprinted embedded CSS/JS | Tradeoff |
| Performance | writes ~49k/s integrated | leads healthz/home/login/todos | leads logout/static/bench rows | Rust on HTML pages, Blood on static + DB-write rows |
| Build & binary | ~8s cold, 18.6MB | ~80s cold release (fat LTO), 12.3MB | ~22s fresh-clone build / ~19s rebuild, ~3.9MB | Go builds, Blood ships smallest |
| Maintainability | sqlc codegen; CI ~1 min | hand-written queries; CI ~9 min | hand-written shim queries; CI check+test+coverage gate in minutes | Tradeoff |

Bottom line: operations are at parity — pick by language and
iteration style, not by checklist. Blood's catch is upstream maturity
(pre-alpha), stated plainly below.

## performance

Measured December 26, 2026 on an Apple M4 (10 cores), localhost,
`wrk -t4 -c100 -d10s` per endpoint, release binaries, `APP_ENV=dev`,
fresh DBs with 100 seeded rows on the internal disk, login-once
cookie reuse, 2 alternating rounds — the [fondasi.dev benchmark
protocol](https://fondasi.dev/benchmarks). Auth rate limits were
raised for the run (operator-requested; shipped defaults are
unchanged) and the machine was under noticeable load, so read these
as same-day paired deltas, not absolutes. Writes are count-verified
by row delta. Earlier same-protocol runs and the full write-up:
[fondasi-blood benchmark](https://fondasi.dev/guides/en/fondasi-blood-benchmark).

| endpoint | fondasi-blood | fondasi-rust (ntex) |
|---|---|---|
| `GET /healthz` (DB ping, identical response) | 113k rps | 124k rps |
| `GET /` home | 82k rps | 104k rps |
| `GET /login` | 97k rps | 114k rps |
| `GET /todos` authed (10 rendered) | 53k rps | 71k rps |
| `POST /logout` | 105k rps | 98k rps |
| `GET /static/favicon.svg` (472B both) | 229k rps | 81k rps |
| `GET /bench/notes` (identical response) | 114k rps | 103k rps |
| `POST /bench/notes` (identical, count-verified) | ~95k/s | ~80k/s |

Read deltas, not absolutes — laptop numbers move run to run (the
December 25 run on this same protocol had both stacks faster on
HTML rows). The `/bench/notes` rows use the shipped harness
(`ENABLE_BENCH=true`; responses byte-identical where the protocol
requires it) — there is still no bench endpoint in a normal deploy.
Cold boot to first traffic measured 63ms here vs 68ms for
fondasi-rust on the same box.

> **Crypto warning.** Upstream Blood marks `std.crypto` early
> pre-alpha and unaudited ("don't use them in production"). Password
> hashing here is textbook argon2id (RFC 9106 vector-tested), but
> treat `src/auth/password.blood` as a labeled swap point if you need
> audited crypto for a real launch. Blood itself is pre-alpha with no
> compatibility promise before 1.0 — pin a v0.0.25+ toolchain.

## configuration

Same names as fondasi-rust, with defaults adjusted where the stack
differs (`PORT` is 8082 here vs 8081 there, so both starters run
side by side):

| var | default | notes |
|---|---|---|
| `PORT` | `8082` | listen port (1–65535) |
| `BIND_ADDR` | `127.0.0.1` | bind address; `0.0.0.0` only when an edge/proxy reaches this port directly (e.g. Cloudflare Origin Rule) |
| `DB_PATH` | `./data/app.db` | SQLite file; parent dirs are created |
| `PUBLIC_DIR` | `public` | hand-placed files served at `/public/<path>` (operator-owned, sync beside the binary) |
| `GOOGLE_CLIENT_ID` / `GOOGLE_CLIENT_SECRET` | _(unset)_ | Google OAuth; both required together, button hidden when unset. Register `<BASE_URL>/auth/google/callback` in Google Cloud Console |
| `BASE_URL` | `http://localhost:8082` | must be http(s); localhost refused in prod |
| `APP_ENV` | `dev` | `prod` enables CSRF + Secure cookies + HSTS |
| `WORKERS` | `16` | Worker-pool size for DB routes (1–1024, clamped to host limit). More = deeper write batches, more read contention |
| `ENABLE_BENCH` | `false` | registers the `/bench/notes` harness (benchmarks only; 404 otherwise) |
| `ENABLE_JSON_API` | `false` | `?format=json` surface on the HTML list pages (Bearer API is always on) |
| `TRUST_PROXY` | `false` | honor `CF-Connecting-IP` / `X-Forwarded-For` for client IPs (device-flow audit IPs) |
| `ACCESS_LOG` | `on` | worker access log: `on` \| `errors` \| `off` |
| `GOOGLE_AUTH_URL` / `GOOGLE_TOKEN_URL` / `GOOGLE_USERINFO_URL` | Google defaults | endpoint overrides — exist for tests only |

## development

### structure

```
package.blood       manifest (src: "src" points at the sources below)
src/                all Blood sources, one namespace (fondasi_blood);
                    folders are for humans — Blood modules are namespaces
├── main.blood      entry: load_config → init_db (Shim) → Exchange + WorkerLane serve (BoundServer + worker pool + writer fork)
├── config.blood    env read once, validated, fail-fast
├── util.blood      now_ms, constant-time equality, substring search
├── validate.blood  form-shape checks (valid_email/password/title)
├── assets.blood    APP_JS/THEME_JS embedded constants + asset_path fingerprinting (APP_CSS/FAVICON_SVG in generated_*.blood)
├── handler/
│   ├── router.blood  FondasiRoutes (Exchange) + FondasiWorker (WorkerHandler) + FondasiAppTest: the single route registry + thin dispatch + auth rate limit
│   ├── home.blood    / + /health + /healthz (DB ping) + /static/*
│   ├── auth.blood    /login, /register, /logout handlers
│   ├── todos.blood   /todos* handlers (paginated page, create, toggle, delete)
│   ├── google.blood  Google OAuth login/callback (routes 45-46)
│   ├── public.blood  /public/* serving from cfg.public_dir (route 44)
│   ├── profile.blood /profile + password change
│   ├── admin.blood   /admin user overview
│   ├── api_keys.blood /settings/api-keys
│   ├── api.blood     Bearer JSON API (/api/v1/todos|notes)
│   ├── device.blood  device flow (/device page + start/token API)
│   ├── bench.blood   /bench/notes harness (ENABLE_BENCH only)
│   ├── json.blood    JSON body parsing + response helpers
│   └── *_tests.blood http.call e2e suites per area (auth/todos/api/device/router)
├── db/
│   ├── ffi.blood         shareable Shim extern service (all SQLite C ops) + DbError
│   ├── migrations.blood  MIGRATION_1..8 constants + all_migrations() + init_db() (checksum-tracked)
│   ├── users.blood       users reads via Shim (find by email)
│   ├── sessions.blood    session reads via Shim (resolve by token hash)
│   ├── todos.blood       todo reads via Shim (owner-scoped paginated list/find + counts)
│   ├── notes.blood       notes reads via Shim (owner-scoped)
│   ├── tokens.blood      API token reads (hash lookup, list, touch)
│   ├── devices.blood     device-code reads via Shim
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
│   └── pages/            one file per page (home, auth, todos, settings, device, error) + shared form helpers
└── test_support.blood shared test helpers (unit tests colocate in module files)
ffi/                  vendored SQLite 3.55.0 amalgamation (sqlite3.c/h) + shim.c — see ffi/README.md (top level, sibling of src/)
public/               hand-placed files served at /public/<name> (1-day cache; version filenames to bust; favicon.svg also embeds as FAVICON_SVG + README logo)
justfile            thin wrapper over scripts/dev.sh
scripts/dev.sh      dev lifecycle (dev/dev-bg/status/logs/stop/reset/guard/smoke/check/test/coverage/build/css/favicon)
prompts/            deploy-systemd.md, update-systemd.md
tools/zigwrap/      clang→zig-cc shim for local Linux cross-compile (see prompts/)
.github/workflows/  ci.yml (CSS+favicon drift, check, test, coverage gate + Codecov)
```

Blood has no `include_str!` and no template files, so migrations are
string constants and pages are builder functions — that is the
Blood-native shape of the fondasi pattern, not a compromise.

### dev server: human vs agent

| Command | What it does |
|---|---|
| `./scripts/dev.sh dev` | foreground watch-reload (rebuilds + restarts on change; Ctrl+C stops) |
| `./scripts/dev.sh dev-bg` | build + detached server, waits for `/health` |
| `./scripts/dev.sh status` | pid, URL, health, last log lines |
| `./scripts/dev.sh logs` | last 50 log lines (`--follow` to tail) |
| `./scripts/dev.sh restart` | stop + start again (rebuilds) |
| `./scripts/dev.sh stop` | graceful stop |
| `./scripts/dev.sh reset` | stop, delete dev DB, restart (migrations re-run) |
| `./scripts/dev.sh check` / `test` | `blood check` / `blood test` |
| `./scripts/dev.sh build` | release binary → `.fondasi-blood/app` |
| `./scripts/dev.sh css` | regenerate `src/generated_css.blood` from `web/assets/input.css` (needs bun) |
| `./scripts/dev.sh favicon` | re-embed `public/favicon.svg` into `src/generated_favicon.blood` |
| `./scripts/dev.sh coverage` | reachability coverage report + gate (`lcov.info`) |
| `./scripts/dev.sh guard` | exit 1 if a managed server runs or the port is taken |
| `./scripts/dev.sh smoke` | anon → register → signed-in → bounce → todos (exit-code verdict) |
| `./scripts/dev.sh url` | print the dev URL |

Prefer raw `blood`? `blood check && blood test`, then
`blood build --release --opt 3 --lto full fondasi_blood.main -o fondasi-blood`,
load `.env` (`set -a; . ./.env; set +a`), run `./fondasi-blood`.

- Human: `./scripts/dev.sh dev` (foreground, Ctrl+C to stop).
- AI agent: `dev-bg` (detached), then `status` / `logs` / `stop` /
  `restart` / `reset` as needed. After editing `.blood` files, run
  `restart` (it rebuilds). Never run two servers.

### testing

```sh
./scripts/dev.sh check   # blood check
./scripts/dev.sh test    # blood test — 74 tests
```

The suite mixes colocated unit tests (bottom of the module they
exercise, including every page builder), direct-DB tests, and
`http.call` end-to-end suites per handler area over temp-file
databases. CI (`.github/workflows/ci.yml`, Linux only) runs the
same two plus CSS+favicon drift checks, a hard coverage gate (a
new function no test reaches fails the build), and uploads
reachability coverage to Codecov (`./scripts/dev.sh coverage`
prints the same report locally) — features do not ship green
without tests.

### adding a feature

Same steps every time (example: posts):

1. **DB**: add `MIGRATION_N` in `src/db/migrations.blood` + register
   it in `all_migrations()`. Never edit an applied migration.
2. **Queries**: typed functions in the domain file under `src/db/`
   (`src/db/todos.blood` style) over the `Shim` extern service —
   prepared statements cached in `ffi/shim.c` (add one there when the
   query shape is new), one function per query, owner-scoping in SQL.
   List reads are paginated (`LIMIT/OFFSET` + a `COUNT` for totals);
   never fetch-all to render a page.
3. **Page**: fragment/page functions in `src/templates/pages/<page>.blood`
   built on the shell for the audience (`layout` guest,
   `auth_layout`, `app_layout` in `src/templates/layout.blood`). User
   data only via `b.text` and `Buffer.open` attrs (escaped by
   construction); `raw_trusted` interpolations of user data go
   through `attr_escape` first. POST forms need the hidden
   `csrf_token` field (see `hidden_csrf`). Shape checks for fields
   being added go in `src/validate.blood`.
4. **Route**: add the handler in `src/handler/<domain>.blood`, a fresh
   route id (unique per path — aliases need their own id) plus a
   dispatch arm in `src/handler/router.blood`, registered in **both**
   `register_app_routes` (tests) and `FondasiRoutes` (production,
   `BodyPlan.Worker` for DB routes, inline only for static/health).
   GET renders the full page; enhanced POSTs return
   `todo_list_fragment`-style partials when `wants_partial(req)`.
5. **Tests**: unit test at the bottom of the module it exercises;
   e2e in `src/handler/<area>_tests.blood` following the register →
   act → assert pattern (helpers in `src/test_support.blood`).
6. **Verify**: `./scripts/dev.sh check && ./scripts/dev.sh test && ./scripts/dev.sh coverage`,
   then click through it (restart the bg server to pick up changes —
   `dev-bg` rebuilds on every start).

## deploy

You need: a VPS with SSH access, this repo pushed to GitHub, and
optionally a domain (write `none` in the prompt if you don't have one —
the app will run on `http://SERVER_IP:PORT`).

### How it works — deploy theory in 30 seconds

The server is deliberately dumb: it only stores the finished app
(binary + `.env` + database) and runs it. Nothing is ever built or
edited on the server — no toolchain, no git clone, no surprises.

1. **Build at home.** Your machine builds the release binary
   (`blood build --release --opt 3 --lto full`) and hashes it.
2. **Ship, then verify.** The agent uploads to `/tmp` on the server
   and re-checks the hash — a corrupted upload is caught before
   anything stops.
3. **Swap.** Stop the service, keep the old binary as `server.prev`,
   move the new binary in, start.
4. **Rollback is one copy.** If health checks fail, the previous
   binary is restored in seconds. The database was backed up first
   (`sqlite3 .backup`), so data can come back too.

The one folder synced beside the binary is `public/` (hand-placed
files for `/public/*`); the prompts create it on the server.
Everything else ships inside the binary. That whole flow lives in
`prompts/` — one file per job:

| target | first deploy | routine update |
|---|---|---|
| bare VPS (systemd) | `prompts/deploy-systemd.md` | `prompts/update-systemd.md` |

First-deploy prompts open with placeholders for you to fill (app name,
server, domain-or-`none`, port); update prompts need no editing at
all. Reference the file from your agent
(`@prompts/deploy-systemd.md` in terminal, or paste its contents in
web chat), answer its questions, and read the green checks (matching
hashes, health 200, backup kept). Rollback steps are inside if
anything is red — no manual SSH or `systemctl` from you, ever.

### Before you go live

- [ ] `APP_ENV=prod` and `BASE_URL` is your real `https://` domain
      (the app refuses to boot otherwise).
- [ ] HTTPS in front (Caddy/Cloudflare): prod cookies are `Secure`.
- [ ] If Google login is used: `GOOGLE_CLIENT_ID`/`GOOGLE_CLIENT_SECRET`
      set and `<BASE_URL>/auth/google/callback` registered in Google
      Cloud Console.
- [ ] Read the crypto warning above. `std.crypto` is unaudited
      upstream — decide consciously whether your launch can accept
      that, or swap `src/auth/password.blood`'s two crypto functions.
- [ ] Blood itself is pre-alpha upstream (no compatibility promise
      before 1.0): pin a v0.0.25+ toolchain and expect upgrade work.
- [ ] Restore drill: copy `app.db` aside, boot against the copy.
- [ ] `./scripts/dev.sh test` green on the commit you deploy.

## Not yet (deliberate v1 scope)

No password reset/email verification or mail drivers/jobs, notes
HTML pages or full-text search (notes exist at the DB + JSON API
level), per-IP rate limiting (the auth limiter is one global
per-process bucket), multipart API bodies, file uploads, Docker, or
a PostgreSQL variant. Each is a swap point behind the existing
shapes (mail would slot in as a `src/middleware/`-style module; a PG
template would reuse the worker-offload route plan). The boring
core — config, migrations, sessions, headers, tests, dev/deploy
lifecycle — is the part that should not be reinvented per project.

## License

MIT — see [LICENSE](LICENSE).
