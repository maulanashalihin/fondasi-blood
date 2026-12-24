# AGENTS.md — fondasi-blood

Guidelines for AI coding agents working in this repository. Read this
before adding code; the README documents features, this file keeps new
code structurally consistent.

## Stack

- **Blood, one static binary.** Deps: `http`, `sql`, `sql.sqlite`
  (`bsqlite`, pure Blood/SQLite — no system libraries).
- **Server-rendered HTML** via `http.HtmlBuf` → `http.SafeHtml`.
  User data only through `b.text`/`b.attr` (auto-escaped); raw
  strings are for markup this package wrote itself.
- **SQLite** through typed `sql"..."` queries + `@derive(sql.Row)`
  structs. No ORM, no codegen.

## Layout (hard rules)

1. **All sources live in `src/`** (`package.blood` declares
   `src: "src"`), one package/namespace (`fondasi_blood`) — folders
   organize files for humans, mirroring fondasi-rust (`db/`,
   `auth/`, `handler/`, `middleware/`, `templates/`); Blood modules
   are namespaces, so a file in a subfolder still declares
   `namespace fondasi_blood`. Handlers live in
   `src/handler/<domain>.blood`, SQL in `src/db/<domain>.blood`,
   auth mechanics in `src/auth/`, cross-cutting helpers in
   `src/middleware/`, rendering in `src/templates/`. Composition
   (the single route registry + thin dispatch) is
   `src/handler/router.blood` only. New domain =
   `src/db/<domain>.blood` + `src/handler/<domain>.blood` + page
   functions in `src/templates/pages.blood` + checks in
   `src/validate.blood` + one route id/arm in
   `src/handler/router.blood`. Never register routes anywhere else
   (the `FondasiApp.routes` + `dispatch` pair is the single registry).
2. **All SQL lives in `src/db/`** as one typed function per query
   (see `src/db/todos.blood`), parameterized with `sql"$var"`.
   Owner-scoping (`AND user_id = $user_id`) belongs in SQL, not in
   handler checks. Handlers never build SQL strings by hand.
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

## Auth invariants (do not break)

- Passwords: argon2id PHC string `argon2id$v=19$m=M,t=T,p=P$salt$tag`
  (hex). `verify_password` reads cost params from the stored string —
  raising constants must keep old hashes verifiable.
- Sessions: cookie carries the raw 256-bit token; DB stores only
  `sha256(token)`. Logout deletes the row. Expiry checked in SQL
  (`expires_at > now`).
- Unknown-email login still runs a full argon2id verify against
  `DUMMY_HASH` (handler/router.blood) — keep the timing uniform.
- Rate limit: 30 auth attempts/minute fixed window in
  `FondasiApp.handle` (atomics). It is global per process — a
  documented swap point, not a per-IP guarantee.
- `std.crypto` is upstream pre-alpha/unaudited. `hash_password` /
  `verify_password` are the only crypto call sites for passwords;
  keep it that way so the swap stays two functions.

## Commands

- Human: `./scripts/dev.sh dev` (foreground). Agent: `dev-bg`,
  `status`, `logs`, `stop`, `restart`, `reset` (see README table).
- The bg binary is static: after editing `.blood` files, run
  `./scripts/dev.sh restart` (it rebuilds). Never run two servers.
- Verify before finishing: `./scripts/dev.sh check` and
  `./scripts/dev.sh test` green. New features add tests following
  the `src/app_tests.blood` pattern (register → act → assert on status,
  headers, and body via `http.call` + `sql.sqlite.MemoryWith`).

## Style

- Boring over clever: if a helper cannot be explained in one
  sentence, it does not belong in the starter.
- Match the surrounding Blood idioms (`let` locals are mutable
  until borrowed; `mut`/`move`/`view` are call-site conventions —
  let `blood check` guide you). Keep changes minimal; delete dead
  code instead of leaving shims.
- No emojis in UI copy. No inline event handlers (CSP): behavior
  lives in `assets.blood`'s `APP_JS`, styles in `APP_CSS`. Styles are
  token-only: `APP_CSS` carries the beUI semantic token layer
  (`--background`, `--foreground`, `--card`, `--primary`,
  `--muted-foreground`, `--border`, `--destructive`, `--success`, …)
  copied values-verbatim from fondasi-rust's
  `web/assets/input.css`, flipping under `.dark` on `<html>` (boot
  script + toggle in templates/layout.blood / APP_JS, same
  `fondasi-theme` semantics as fondasi-rust's theme.js). Outside
  the token definitions at the top of `APP_CSS`, never palette or
  hex literals — reference `var(--…)` tokens.
