# First deploy — fondasi-blood on a bare VPS (systemd)

Reference this file from your AI agent (`@prompts/deploy-systemd.md`) and
fill in the placeholders. The server is deliberately dumb: it stores the
finished binary + `.env` + database and runs it. Nothing is built on the
server.

Placeholders:

- `APP` — service/user name, e.g. `myapp`
- `SERVER` — SSH target, e.g. `root@203.0.113.10`
- `DOMAIN` — e.g. `app.example.com`, or `none` (serve on http://SERVER_IP:PORT)
- `PORT` — e.g. `8082`

## Steps

1. **Build at home** — cross-compile for Linux with zig, the same
   strategy as fondasi-rust's prompts (macOS/Windows laptop → Linux
   VPS binary; nothing is built on the server):

   Prerequisites: Blood v0.0.23+ (`fondasi setup --blood`), zig
   (macOS: `brew install zig`; Linux: package manager or ziglang.org),
   python3. The repo ships a `clang` shim at `tools/zigwrap/clang`
   that forwards Blood's compiler calls to `zig cc` (it drops the
   GNU-ld args zig rejects and maps `-march=x86` → `x86-64`);
   `BLOOD_CPU=generic` sidesteps a Blood lowerer bug (present in
   0.0.22 and 0.0.23) that rejects every x86_64 target with
   `unknown CPU: 'x86'`. Both workarounds can be deleted once
   upstream fixes the lowerer.

   ```sh
   blood pkg fetch   # fresh clone: materialize deps first (scripts/dev.sh does this too)
   blood check && blood test && python3 scripts/coverage_lcov.py lcov.info   # coverage gate: red here = stop, do not ship (new functions need tests reaching them; see AGENTS.md)
   BLOOD_CPU=generic PATH="$PWD/tools/zigwrap:$HOME/.blood/bin:$PATH" \
     blood build --release --opt 3 --lto full --target linux-x64 fondasi_blood.main -o fondasi-blood
   file fondasi-blood   # must say: ELF 64-bit LSB ... x86-64
   sha256sum fondasi-blood   # darwin: shasum -a 256 fondasi-blood
   ```

   (On a Linux host you may skip the wrapper, `BLOOD_CPU`, and
   `--target` and build natively.)

2. **Prepare the server**:

   ```sh
   ssh SERVER "id APP || useradd --system --create-home --home-dir /opt/APP APP"
   ssh SERVER "mkdir -p /opt/APP/data /opt/APP/public && chown -R APP:APP /opt/APP"
   ```

3. **Ship and verify the hash** (never stop the working binary before
   the new one is verified):

   ```sh
   scp fondasi-blood SERVER:/tmp/APP.new
   ssh SERVER "sha256sum /tmp/APP.new"   # must match step 1
   ```

4. **Write `/opt/APP/.env`** on the server (never commit it):

   ```dotenv
   PORT=<PORT>
   # BIND_ADDR=0.0.0.0  # uncomment only when an edge (e.g. Cloudflare Origin Rule) reaches this port directly; default 127.0.0.1 behind a local proxy
   DB_PATH=/opt/APP/data/app.db
   BASE_URL=https://<DOMAIN>     # or http://SERVER_IP:<PORT> when DOMAIN=none
   APP_ENV=prod
   # WORKERS=16                  # optional: DB-route worker pool size (default 16)
   ```

   `chown APP:APP /opt/APP/.env && chmod 600 /opt/APP/.env`

5. **Install the systemd unit** `/etc/systemd/system/APP.service`:

   ```ini
   [Unit]
   Description=APP (fondasi-blood)
   After=network.target

   [Service]
   User=APP
   WorkingDirectory=/opt/APP
   EnvironmentFile=/opt/APP/.env
   ExecStart=/opt/APP/server
   Restart=on-failure

   [Install]
   WantedBy=multi-user.target
   ```

6. **Swap in and start**:

   ```sh
   ssh SERVER "install -m 0755 /tmp/APP.new /opt/APP/server && systemctl daemon-reload && systemctl enable --now APP"
   ```

7. **Verify**: `ssh SERVER "curl -fsS http://127.0.0.1:<PORT>/healthz"` →
   `ok` (`/healthz` pings the migrated DB; the static `/health` would
   answer even if SQLite were broken). Then load the site in a browser
   (through your domain/proxy when `DOMAIN` is set) and register an account.

## Notes

- HTTPS: put Caddy or Cloudflare in front (see fondasi-rust's
  `setup-caddy.md` / `setup-cloudflare.md` prompts for the shape) and
  set `BASE_URL=https://<DOMAIN>`. `APP_ENV=prod` turns on CSRF checks
  and Secure cookies — both assume TLS at the edge.
- Backup: stop the service (`systemctl stop APP`) and copy
  `/opt/APP/data/app.db`, or use `sqlite3 app.db ".backup backup.db"`
  while it runs. Restore drill: copy a backup back and boot once.
- Rollback: the update prompt keeps `server.prev`; restoring it is one
  `cp` plus a restart.
