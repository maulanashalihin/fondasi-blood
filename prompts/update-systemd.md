# Routine update — fondasi-blood (systemd)

No placeholders: the first deploy left `APP`, `SERVER`, and `PORT` in
the unit file `/etc/systemd/system/<app>.service` and `/opt/<app>/.env`
on the server. Reference this file from your AI agent
(`@prompts/update-systemd.md`). Every step is checkable; stop and
report at the first red check.

## Steps

1. **Build at home** — the same zig cross-compile as step 1 of
   `deploy-systemd.md` (`BLOOD_CPU=generic`, `tools/zigwrap/clang`
   first on PATH, `--target linux-x64`); on a Linux host build
   natively without them:

   ```sh
   blood pkg fetch   # no-op once deps are materialized locally
   blood check && blood test && python3 scripts/coverage_lcov.py lcov.info   # coverage gate: red here = stop, do not ship (new functions need tests reaching them; see AGENTS.md)
   BLOOD_CPU=generic PATH="$PWD/tools/zigwrap:$HOME/.blood/bin:$PATH" \
     blood build --release --opt 3 --lto full --target linux-x64 fondasi_blood.main -o fondasi-blood
   file fondasi-blood   # must say: ELF 64-bit LSB ... x86-64
   sha256sum fondasi-blood   # darwin: shasum -a 256 fondasi-blood
   ```

2. **Did the schema change?** `git diff <last-deployed>..HEAD -- src/db/migrations.blood`
   (or just look for new `MIGRATION_` constants). If yes, back up the
   database before touching anything:

   ```sh
   ssh SERVER "sqlite3 /opt/APP/data/app.db \".backup /opt/APP/data/app.db.prev-$(date +%Y%m%d%H%M)\""
   ```

   (Online-safe under WAL — never `cp` a live `app.db`. Needs `sqlite3`
   on the server; if it is absent, stop the service, `cp`, then start it.)

   (Replace `APP` with the service name from the unit file.)

3. **Ship and verify**:

   ```sh
   scp fondasi-blood SERVER:/tmp/APP.new
   ssh SERVER "sha256sum /tmp/APP.new"   # must match step 1
   ```

4. **Swap** (keep the old binary as `server.prev`):

   ```sh
   ssh SERVER "systemctl stop APP && cp /opt/APP/server /opt/APP/server.prev && install -m 0755 /tmp/APP.new /opt/APP/server && mkdir -p /opt/APP/public && systemctl start APP"
   ```

5. **Verify**: `ssh SERVER "curl -fsS http://127.0.0.1:<PORT>/healthz"` →
   `ok` (DB ping — proves the migrated database answers), then load two
   or three pages in a browser. `<PORT>` is in `/opt/APP/.env`.

6. **Rollback if anything is red**:

   ```sh
   ssh SERVER "systemctl stop APP && cp /opt/APP/server.prev /opt/APP/server && systemctl start APP"
   ```

   If the schema changed and you backed up in step 2, also restore the
   `app.db.prev-*` file (stop the service first). Migrations are
   forward-only: rolling code back over a migrated database can fail,
   which is exactly what the backup is for.
