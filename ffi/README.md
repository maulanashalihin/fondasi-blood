# ffi/ — vendored SQLite C engine

- `sqlite3.c` / `sqlite3.h`: the **SQLite 3.50.4 amalgamation**
  (https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip), public
  domain. It is compiled into the app binary by Blood's FFI `Link`
  (`c_sources` in `package.blood`), so deploys stay one static binary —
  no system libsqlite3 at runtime.
- `shim.c`: the thin Blood-facing layer (thread-local connections,
  cached prepared statements, flat buffer returns). All type-unsafe C
  lives here, behind the shareable `Shim` extern service declared in
  `src/db/ffi.blood`.

To update SQLite: download a newer amalgamation zip from sqlite.org,
replace `sqlite3.c`/`sqlite3.h`, bump the version note above, and run
`./scripts/dev.sh test`.
