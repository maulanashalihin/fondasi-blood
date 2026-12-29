# AGENTS.md — fondasi-blood

Guidelines for AI coding agents working in this repository. Read this
before adding code; the README documents features, this file keeps new
code structurally consistent.

## Stack

- **Blood v0.0.25+, one static binary.** Deps: `http` (its
  `html` submodule provides `html.Buffer`/`html.Html`, which replaced
  `http.HtmlBuf`/`http.SafeHtml` in 0.0.23) and `bsqlite`, plus the
  vendored SQLite C amalgamation (`ffi/sqlite3.c`, 3.55.0) behind a
  thin C shim (`ffi/shim.c`) — see `ffi/README.md`. No `sql` package.
  (`experiment/bsqlite-engine` branch: `DB_ENGINE=bsqlite` selects the
  pure-Blood engine; default remains `amalgamation`.)
- **Server shape:** `http.Exchange` + `WorkerLane`. The static
  `/health` and static assets are answered inline by the reactor
  (`FondasiRoutes`); the DB-ping `/healthz` and every other DB route
  run on the worker pool (`FondasiWorker`, `BodyPlan.Worker`).
- **Server-rendered HTML** via `html.Buffer` → `html.Html`.
  User data only through `b.text`/`b.attr` (auto-escaped); raw
  strings are for markup this package wrote itself.
- **SQLite** through the shareable `Shim` service (`src/db/shim.blood`),
  with two providers behind it: `Shim.CAmalgamation`
  (`src/db/ffi.blood`, vendored C over FFI: thread-local connections +
  cached prepared statements in C; default) and `Shim.Bsql`
  (`src/db/bsqlite_shim.blood`, pure Blood over pkg/bsqlite), selected
  by `DB_ENGINE` in config/main. Reads call the shim directly from
  workers; writes go through the group-commit writer actor
  (`src/db/writer.blood`). No ORM, no codegen.
- **Brand parity with fondasi-rust, one deliberate difference:** the
  slab in the brand mark/favicon is Blood red `#FF0000` (Rust orange
  `#F46623`). The favicon artwork is otherwise byte-identical to
  Rust's (472B, served at `/static/favicon.svg`); the inline brand
  mark in `templates/layout.blood` follows the same red.

## Layout (hard rules)

1. **All sources live in `src/`** (`package.blood` declares
   `src: "src"`), one package/namespace (`fondasi_blood`) — folders
   organize files for humans, mirroring fondasi-rust (`db/`,
   `auth/`, `handler/`, `middleware/`, `templates/`); Blood modules
   are namespaces, so a file in a subfolder still declares
   `namespace fondasi_blood`. Handlers live in
   `src/handler/<domain>.blood`, DB access in `src/db/<domain>.blood`,
   auth mechanics in `src/auth/`, cross-cutting helpers in
   `src/middleware/`, rendering in `src/templates/`. Composition
   (the single route registry + thin dispatch) is
   `src/handler/router.blood` only: `FondasiRoutes` (Exchange,
   reactor-inline static `/health` + static assets; `/healthz` is a
   worker route), `FondasiWorker` (WorkerHandler) and
   `FondasiAppTest` (App, tests) all share `dispatch_worker`. Route
   ids are unique per path — an alias path needs its own id and
   dispatch arm (a duplicated id fails boot). New
   domain = `src/db/<domain>.blood` (+ shim prepared statement in
   `ffi/shim.c` when the query shape is new) +
   `src/handler/<domain>.blood` + page functions in
   `src/templates/pages/<page>.blood` + checks in `src/validate.blood` + one
   route id/arm in `src/handler/router.blood` (both registrations).
   Never register routes anywhere else.
2. **All DB access lives in `src/db/`** as one typed function per query
   (see `src/db/todos.blood`). Reads are direct `Shim` calls with
   prepared statements cached in C; writes are `WriteJob`s executed by
   the group-commit writer (`src/db/writer.blood`, send helpers named
   `*_via`). Owner-scoping (`AND user_id = ?`) belongs in SQL, not in
   handler checks. Handlers never build SQL strings by hand; the only
   SQL text outside `ffi/shim.c` is the migration consts and the
   migration bookkeeping queries in `src/db/migrations.blood`.
   List reads are paginated (`LIMIT ? OFFSET ?` newest-first +
   a `COUNT` for totals — `PER_PAGE` lives in the handler); never
   fetch-all to render a page or compute stats (use the count
   functions). Enhanced mutation responses return the first page.
3. **Migrations are consts in `src/db/migrations.blood`**, registered in order in
   `all_migrations()`. Never edit an applied migration — add the
   next `MIGRATION_N`. (Blood has no `include_str!`; embedded string
   consts are the equivalent of fondasi's `.sql` files.)
4. **Env is read once, in `src/config.blood`** (`load_config`, fail-fast
   with every problem printed). Handlers receive `Config`; never
   read `std.sys.Env` elsewhere. New config key = field in `Config`
   + validation + README table row.
5. **Every POST form carries the hidden `csrf_token`** field
   (`hidden_csrf` helper). CSRF is enforced only when
   `APP_ENV=prod`; tests run in dev — do not weaken the prod check
   to make a test pass.
6. **Validation lives in `src/validate.blood`** (`valid_email`,
   `valid_password`, `valid_title` — fondasi's `validate.rs`):
   shape first, then DB. Errors re-render the form
   (422) with the message banner and preserved input; enhanced
   (partial) posts return the fragment with the error banner inside
   it (200) — never a bare 4xx the UI cannot show.
7. **Pages always render through `layout(...)`** so nav stays
   auth-aware and flash/CSRF meta survive. GET = full page;
   `wants_partial(req)` (HX-Request / X-Requested-With: fetch) =
   fragment only, same handler. Forms keep `method`+`action` so
   everything works with JS disabled.
8. **App shell conventions (authed pages)** — `app_layout(...)` is the
   one authed shell (desktop sidebar / mobile drawer / sticky topbar);
   feature pages render a body into it, never a second chrome. The
   shell runs on Alpine + HTMX from unpkg (versions + SRI pinned in
   `head_block`, identical to fondasi-rust): state lives in the
   `fondasiShell` Alpine.data component registered in `APP_JS`
   (`src/assets.blood`) — `drawer` plus the toast stack
   (`pushToast({kind, title, description})`, kinds
   `success|error|info|loading`, 4.2s auto-dismiss paused on
   hover/focus, max 5). The sidebar footer account menu is
   `account_menu()` in `templates/layout.blood` (local Alpine
   `x-data`): new account items (profile, settings) go there as menu
   items, never as new footer buttons. The mobile drawer is Alpine
   `x-show`/`x-transition` on the wrapper's `drawer` state
   (`x-ref`s `menuToggle`/`drawerClose`); scroll-lock comes from the
   wrapper's `x-effect`. Server feedback arrives as flash toasts
   (kind|msg cookie, base64url — see `middleware/flash.blood`; the
   toast-init span seeds the stack, no inline banner anywhere).
   Forms may use `hx-post` etc. directly (HTMX is
   loaded and `htmx:configRequest` adds the CSRF header), or keep
   `data-enhance` (custom fetch speaking the same HX-Request +
   fragment protocol). Icons come from `icon_svg()`. Trap:
   `html.Buffer.open` silently drops `@`-prefixed attribute names
   and names with a mid-name colon (`hx-on:click`,
   `hx-on::after-request`), so Alpine `@click` handlers must be
   emitted via `raw_trusted` markup (see `account_menu`/
   `app_layout`), never `b.open` attrs — `:class`/`:aria-expanded`
   bindings do survive `b.open`. HTMX shorthand handlers
   (`hx-on:click`, `hx-on::after-request`) therefore need
   `raw_trusted` opening tags — the long-form `hx-on="click: …"`
   attribute does not bind in HTMX 2.0.4 (verified live against
   demo-rust). When such a tag carries user data (e.g. a todo title
   in `aria-label`), escape it with `attr_escape` first. The CSP
   (`src/middleware/headers.blood`) mirrors fondasi-rust: unpkg +
   `'unsafe-eval'` for Alpine, and no inline scripts (the pre-paint
   theme boot is `/static/theme.js`, loaded synchronously). Custom
   JS `x-transition` hooks are plain CSS classes (`.fade-*`,
   `.slide-*`, `.menu-*` in `APP_CSS`) — Blood's CSS is hand-written,
   there is no Tailwind utility layer to borrow names from.
   Assets are content-fingerprinted: `asset_path(base, ext, content)`
   in `src/assets.blood` renders `/static/app.<hash12>.css` (SHA-256
   prefix of the const), the router registers those exact paths at
   boot, and the asset routes answer
   `Cache-Control: public, max-age=31536000, immutable` (plain
   `/favicon.svg` keeps a 1h cache). Never serve a changing asset
   from an unfingerprinted URL with a long TTL, and never reach for
   `no-cache` to paper over one — change the content, the URL
   changes too. Styling is Tailwind v4 utilities over the beUI token
   layer (`web/assets/input.css`, `@theme inline` mapping; templates
   carry utilities, never palette classes for themed surfaces):
   `./scripts/dev.sh css` (needs bun) recompiles to
   `src/generated_css.blood` — committed, and CI drift-checks it.
   `./scripts/dev.sh favicon` embeds `public/favicon.svg` the
   same way into `src/generated_favicon.blood` (single favicon
   source; edit the SVG file, never the generated const).
   Never hand-edit the generated file; custom CSS belongs in
   `input.css` only for tokens/base/keyframes/the sidebar-collapse
   rules/Alpine transition hooks.

9. **Machine group** (route ids 27–43, plus public files 44 and
   Google OAuth 45–46, in `handler/router.blood`):
   Bearer JSON API (`/api/v1/todos|notes` CRUD mirroring Rust shapes
   and error texts), device flow (`/api/v1/device/start|token` +
   `/device` approval pages), `GET /events` SSE (SseHub "health"
   topic, 5s ticker frames with uptime only — no queue depth until a
   jobs queue exists), and the bench harness (`/bench/notes`, only
   when `ENABLE_BENCH=true`, else 404). Machine routes skip CSRF
   (Bearer replaces cookies there) and sit on the auth rate limiter
   (device start/token included; the limiter is still the global
   documented swap point, not per-IP). API bodies accept JSON or
   urlencoded forms; multipart is NOT supported (Blood's form parser
   is urlencoded-only — Rust accepts multipart, we document the gap).
   `?format=json` on HTML list pages is gated by `ENABLE_JSON_API`
   (default off) exactly like Rust. Deviations from Rust that are
   deliberate until mail lands: register duplicates get an adapted
   anti-enumeration copy ("Account created — please sign in."), and
   there is no email verification / password-reset surface at all
   (the mail flow is deferred; Google OAuth needs no mail and works
   over the http pkg client — see handler/google.blood).

## Auth invariants (do not break)

- Passwords: argon2id PHC string `argon2id$v=19$m=M,t=T,p=P$salt$tag`
  (hex). `verify_password` reads cost params from the stored string —
  raising constants must keep old hashes verifiable.
- Sessions: cookie carries the raw 256-bit token; DB stores only
  `sha256(token)`. Logout deletes the row. Expiry checked in SQL
  (`expires_at > now`).
- Unknown-email login still runs a full argon2id verify against
  `DUMMY_HASH` (handler/router.blood) — keep the timing uniform.
- Rate limit: 30 auth attempts/minute fixed window via
  `auth_rate_limited` in `src/handler/router.blood` (atomics in the
  Worker/Test layers). It is global per process — a documented swap
  point, not a per-IP guarantee.
- `std.crypto` is upstream pre-alpha/unaudited. `hash_password` /
  `verify_password` are the only crypto call sites for passwords;
  keep it that way so the swap stays two functions.

## Commands

- Human: `./scripts/dev.sh dev` (foreground, watch-reload: edits to
  `src/` or `web/assets/input.css` rebuild + restart the server).
- Agent: `guard` first (exit 1 if a managed server runs or the port
  serves foreign HTTP — never double-start), then `dev-bg`, `status`,
  `logs`, `smoke` (exit-code-verdict end-to-end check against the
  running server), `stop`, `restart`, `reset`, `url`. Exit codes are
  the contract; output lines are for humans.
- The bg binary is static: after editing `.blood` files, run
  `./scripts/dev.sh restart` (it rebuilds). Never run two servers.
- Verify before finishing: `./scripts/dev.sh check` and
  `./scripts/dev.sh test` green. New features add tests: unit tests
  at the bottom of the module they exercise (production code first,
  then a tests banner — discovered by `blood test`, never in the
  release binary); e2e in `src/handler/<area>_tests.blood` following
  the register → act → assert pattern (on status, headers, and body
  via `http.call` on `FondasiAppTest` + a temp-file DB through the
  Shim, with `writer_actor` forked in a `scope`; shared helpers in
  `src/test_support.blood`).
- CI is Linux-only (`.github/workflows/ci.yml`): CSS drift ->
  `blood check` -> `blood test` -> coverage upload. Codecov shows
  *reachability* coverage from `scripts/coverage_lcov.py` (Blood has
  no coverage instrumentation — never quote the percentage as
  instrumented line coverage; the script docstring defines the
  metric, and `codecov.yml` ignores `src/main.blood` like
  fondasi-rust ignores `src/main.rs`). Run it locally with
  `./scripts/dev.sh coverage`. The coverage step is a hard gate: a
  function with no test reachability outside the script's allowlist
  (currently only `health_payload`, called solely by the production
  SSE ticker) fails CI — new features without tests do not ship
  green. Deliberate exceptions go through `--allow-uncovered` in the
  script, never by deleting the gate.
- Clock: `now_ms()` is **monotonic ms since boot, not epoch**
  (verified macOS + Linux). Safe for TTLs/intervals/ordering; never
  compare it against epoch timestamps, never treat a 0 sentinel as
  "long ago" without an explicit `== 0` arm (the hourly token-touch
  gate broke exactly this way on fresh-booted Linux CI runners), and
  never feed it to calendar formatting (`fmt_date_ms` guards this).
- Toolchain: Blood **v0.0.25+** (`scripts/dev.sh` prefers
  `~/.blood/toolchains/v0.0.25` when present). Tests run against a
  temp-file DB per test (unique path + `reset_db` DROP) — the Shim
  switches thread-local connections by path. For Blood syntax/stdlib
  beyond the patterns already in this repo, consult the pinned
  toolchain's own docs (`share/skill/SKILL.md` + `references/` under
  that same toolchain dir) and grep the stdlib source in its
  `std-store/` — never guess an API name or signature.
- There is deliberately no `/bench/notes` endpoint in this app.
  Benchmarks measure the shipped binary from an external temporary
  copy (see README *Performance*); do not add bench routes here.

## Style

- Boring over clever: if a helper cannot be explained in one
  sentence, it does not belong in the starter.
- Match the surrounding Blood idioms (`let` locals are mutable
  until borrowed; `mut`/`move`/`view` are call-site conventions —
  let `blood check` guide you). Keep changes minimal; delete dead
  code instead of leaving shims.
- No emojis in UI copy. No inline event handlers: behavior lives in
  `assets.blood`'s `APP_JS`, styles in `APP_CSS` (the CSP allows
  `'unsafe-inline'` scripts only for the pre-paint theme boot snippet
  in `templates/layout.blood` — see `middleware/headers.blood`). Styles are
  token-only: `APP_CSS` carries the beUI semantic token layer
  (`--background`, `--foreground`, `--card`, `--primary`,
  `--muted-foreground`, `--border`, `--destructive`, `--success`, …)
  copied values-verbatim from fondasi-rust's
  `web/assets/input.css`, flipping under `.dark` on `<html>` (boot
  script + toggle in templates/layout.blood / APP_JS, same
  `fondasi-theme` semantics as fondasi-rust's theme.js). Outside
  the token definitions at the top of `APP_CSS`, never palette or
  hex literals — reference `var(--…)` tokens.
