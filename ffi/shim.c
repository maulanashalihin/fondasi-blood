/* fondasi-blood SQLite shim: thread-local connections + lazily prepared
   cached statements over the vendored SQLite amalgamation (ffi/sqlite3.c).
   Every Blood-facing function takes the DB path as its first (ptr,len)
   argument and ensures the calling carrier thread's connection matches
   it (closing and reopening on path switch — used by tests).
   Statements are prepared lazily on first use because ensure_open may
   run before migrations have created the tables.
   Return codes: 0 ok, 1 not-found/no-row, <0 error. */
#include <sqlite3.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static _Thread_local sqlite3 *g_db;
static _Thread_local char *g_path;
static _Thread_local sqlite3_stmt *st_user_by_email;
static _Thread_local sqlite3_stmt *st_user_create;
static _Thread_local sqlite3_stmt *st_session_create;
static _Thread_local sqlite3_stmt *st_session_resolve;
static _Thread_local sqlite3_stmt *st_session_delete;
static _Thread_local sqlite3_stmt *st_todo_count;
static _Thread_local sqlite3_stmt *st_todo_count_state;
static _Thread_local sqlite3_stmt *st_todo_list;
static _Thread_local sqlite3_stmt *st_todo_find;
static _Thread_local sqlite3_stmt *st_todo_create;
static _Thread_local sqlite3_stmt *st_todo_set_done;
static _Thread_local sqlite3_stmt *st_todo_delete;
static _Thread_local sqlite3_stmt *st_user_update_name;
static _Thread_local sqlite3_stmt *st_user_update_password;
static _Thread_local sqlite3_stmt *st_user_count_all;
static _Thread_local sqlite3_stmt *st_users_recent;
static _Thread_local sqlite3_stmt *st_session_delete_user;
static _Thread_local sqlite3_stmt *st_todo_set_title;
static _Thread_local sqlite3_stmt *st_note_create;
static _Thread_local sqlite3_stmt *st_note_find;
static _Thread_local sqlite3_stmt *st_note_list;
static _Thread_local sqlite3_stmt *st_note_count;
static _Thread_local sqlite3_stmt *st_note_update;
static _Thread_local sqlite3_stmt *st_note_delete;
static _Thread_local sqlite3_stmt *st_token_create;
static _Thread_local sqlite3_stmt *st_token_by_hash;
static _Thread_local sqlite3_stmt *st_token_list;
static _Thread_local sqlite3_stmt *st_token_revoke;
static _Thread_local sqlite3_stmt *st_token_touch;
static _Thread_local sqlite3_stmt *st_device_create;
static _Thread_local sqlite3_stmt *st_device_by_hash;
static _Thread_local sqlite3_stmt *st_device_by_user_code;
static _Thread_local sqlite3_stmt *st_device_approve;
static _Thread_local sqlite3_stmt *st_device_deny;
static _Thread_local sqlite3_stmt *st_device_pending;
static _Thread_local sqlite3_stmt *st_device_consume_clear;
static _Thread_local sqlite3_stmt *st_device_mark_polled;
static _Thread_local sqlite3_stmt *st_device_delete;
static _Thread_local sqlite3_stmt *st_device_purge;
static _Thread_local sqlite3_stmt *st_user_by_google;
static _Thread_local sqlite3_stmt *st_user_link_google;

static void close_current(void) {
    if (st_user_link_google) sqlite3_finalize(st_user_link_google);
    if (st_user_by_google) sqlite3_finalize(st_user_by_google);
    if (st_device_purge) sqlite3_finalize(st_device_purge);
    if (st_device_delete) sqlite3_finalize(st_device_delete);
    if (st_device_mark_polled) sqlite3_finalize(st_device_mark_polled);
    if (st_device_consume_clear) sqlite3_finalize(st_device_consume_clear);
    if (st_device_pending) sqlite3_finalize(st_device_pending);
    if (st_device_deny) sqlite3_finalize(st_device_deny);
    if (st_device_approve) sqlite3_finalize(st_device_approve);
    if (st_device_by_user_code) sqlite3_finalize(st_device_by_user_code);
    if (st_device_by_hash) sqlite3_finalize(st_device_by_hash);
    if (st_device_create) sqlite3_finalize(st_device_create);
    if (st_token_touch) sqlite3_finalize(st_token_touch);
    if (st_token_revoke) sqlite3_finalize(st_token_revoke);
    if (st_token_list) sqlite3_finalize(st_token_list);
    if (st_token_by_hash) sqlite3_finalize(st_token_by_hash);
    if (st_token_create) sqlite3_finalize(st_token_create);
    if (st_note_delete) sqlite3_finalize(st_note_delete);
    if (st_note_update) sqlite3_finalize(st_note_update);
    if (st_note_count) sqlite3_finalize(st_note_count);
    if (st_note_list) sqlite3_finalize(st_note_list);
    if (st_note_find) sqlite3_finalize(st_note_find);
    if (st_note_create) sqlite3_finalize(st_note_create);
    if (st_todo_set_title) sqlite3_finalize(st_todo_set_title);
    if (st_session_delete_user) sqlite3_finalize(st_session_delete_user);
    if (st_users_recent) sqlite3_finalize(st_users_recent);
    if (st_user_count_all) sqlite3_finalize(st_user_count_all);
    if (st_user_update_password) sqlite3_finalize(st_user_update_password);
    if (st_user_update_name) sqlite3_finalize(st_user_update_name);
    if (st_todo_delete) sqlite3_finalize(st_todo_delete);
    if (st_todo_set_done) sqlite3_finalize(st_todo_set_done);
    if (st_todo_create) sqlite3_finalize(st_todo_create);
    if (st_todo_find) sqlite3_finalize(st_todo_find);
    if (st_todo_list) sqlite3_finalize(st_todo_list);
    if (st_todo_count_state) sqlite3_finalize(st_todo_count_state);
    if (st_todo_count) sqlite3_finalize(st_todo_count);
    if (st_session_delete) sqlite3_finalize(st_session_delete);
    if (st_session_resolve) sqlite3_finalize(st_session_resolve);
    if (st_session_create) sqlite3_finalize(st_session_create);
    if (st_user_create) sqlite3_finalize(st_user_create);
    if (st_user_by_email) sqlite3_finalize(st_user_by_email);
    st_user_by_email = st_user_create = st_session_create = st_session_resolve = 0;
    st_session_delete = st_todo_count = st_todo_count_state = st_todo_list = st_todo_find = 0;
    st_todo_create = st_todo_set_done = st_todo_delete = 0;
    st_user_update_name = st_user_update_password = st_user_count_all = 0;
    st_users_recent = st_session_delete_user = st_todo_set_title = 0;
    st_note_create = st_note_find = st_note_list = st_note_count = 0;
    st_note_update = st_note_delete = st_token_create = st_token_by_hash = 0;
    st_token_list = st_token_revoke = st_token_touch = st_device_create = 0;
    st_device_by_hash = st_device_by_user_code = st_device_approve = 0;
    st_device_deny = st_device_pending = st_device_consume_clear = 0;
    st_device_mark_polled = st_device_delete = st_device_purge = 0;
    st_user_by_google = st_user_link_google = 0;
    if (g_db) sqlite3_close(g_db);
    free(g_path);
    g_db = 0;
    g_path = 0;
}

static int ensure_open(const unsigned char *path, size_t len) {
    if (g_db && g_path && strlen(g_path) == len && memcmp(g_path, path, len) == 0)
        return SQLITE_OK;
    close_current();
    char *copy = malloc(len + 1);
    if (!copy) return -1;
    memcpy(copy, path, len);
    copy[len] = '\0';
    g_path = copy;
    int rc = sqlite3_open(copy, &g_db);
    if (rc != SQLITE_OK) return rc;
    sqlite3_exec(g_db, "PRAGMA journal_mode=WAL", 0, 0, 0);
    sqlite3_exec(g_db, "PRAGMA synchronous=NORMAL", 0, 0, 0);
    sqlite3_exec(g_db, "PRAGMA busy_timeout=5000", 0, 0, 0);
    sqlite3_exec(g_db, "PRAGMA foreign_keys=ON", 0, 0, 0);
    sqlite3_exec(g_db, "PRAGMA cache_size=-16384", 0, 0, 0);
    return SQLITE_OK;
}

static int prep(sqlite3_stmt **pp, const char *sql) {
    if (*pp) return SQLITE_OK;
    return sqlite3_prepare_v2(g_db, sql, -1, pp, 0);
}

static void copy_text(sqlite3_stmt *st, int col, unsigned char *buf, size_t cap, long long *len_out) {
    const unsigned char *txt = sqlite3_column_text(st, col);
    int n = sqlite3_column_bytes(st, col);
    long long full = n;
    if (n > (int)cap) n = (int)cap;
    if (txt && n > 0) memcpy(buf, txt, n);
    *len_out = full;
}

int shim_ensure(const unsigned char *path, size_t len) {
    return ensure_open(path, len);
}

/* Generic exec (multi-statement SQL: migrations, DDL). */
int shim_exec(const unsigned char *path, size_t plen, const unsigned char *sql, size_t sql_len) {
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    char *copy = malloc(sql_len + 1);
    if (!copy) return -1;
    memcpy(copy, sql, sql_len);
    copy[sql_len] = '\0';
    int rc = sqlite3_exec(g_db, copy, 0, 0, 0);
    free(copy);
    return rc;
}

/* Generic single-int query. out[0]=value. 0 row, 1 no row, <0 err. */
int shim_query_int(const unsigned char *path, size_t plen, const unsigned char *sql, size_t sql_len,
                   long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    char *copy = malloc(sql_len + 1);
    if (!copy) return -1;
    memcpy(copy, sql, sql_len);
    copy[sql_len] = '\0';
    sqlite3_stmt *st;
    int rc = sqlite3_prepare_v2(g_db, copy, -1, &st, 0);
    free(copy);
    if (rc != SQLITE_OK) return -2;
    rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        out[0] = sqlite3_column_int64(st, 0);
        sqlite3_finalize(st);
        return 0;
    }
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? 1 : -3;
}

/* Generic single-text query. out[0]=bytes written (<= cap), buf receives text. */
int shim_query_text(const unsigned char *path, size_t plen, const unsigned char *sql, size_t sql_len,
                    unsigned char *buf, size_t cap, long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    char *copy = malloc(sql_len + 1);
    if (!copy) return -1;
    memcpy(copy, sql, sql_len);
    copy[sql_len] = '\0';
    sqlite3_stmt *st;
    int rc = sqlite3_prepare_v2(g_db, copy, -1, &st, 0);
    free(copy);
    if (rc != SQLITE_OK) return -2;
    rc = sqlite3_step(st);
    if (rc == SQLITE_ROW) {
        long long full;
        copy_text(st, 0, buf, cap, &full);
        out[0] = full;
        sqlite3_finalize(st);
        return 0;
    }
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? 1 : -3;
}

/* out: [id, created_at, email_len, pass_len, name_len, role_len, verified_at, google_len] */
static int fill_user_row(sqlite3_stmt *st, long long *out,
                         unsigned char *emailbuf, size_t emailcap,
                         unsigned char *passbuf, size_t passcap,
                         unsigned char *namebuf, size_t namecap,
                         unsigned char *rolebuf, size_t rolecap,
                         unsigned char *googlebuf, size_t googlecap,
                         int id_col, int email_col, int pass_col,
                         int name_col, int role_col, int verified_col, int created_col, int google_col) {
    out[0] = sqlite3_column_int64(st, id_col);
    out[1] = sqlite3_column_int64(st, created_col);
    copy_text(st, email_col, emailbuf, emailcap, &out[2]);
    copy_text(st, pass_col, passbuf, passcap, &out[3]);
    copy_text(st, name_col, namebuf, namecap, &out[4]);
    copy_text(st, role_col, rolebuf, rolecap, &out[5]);
    out[6] = sqlite3_column_int64(st, verified_col);
    copy_text(st, google_col, googlebuf, googlecap, &out[7]);
    return 0;
}

int shim_user_by_email(const unsigned char *path, size_t plen,
                       const unsigned char *email, size_t email_len,
                       long long *out, size_t nout,
                       unsigned char *emailbuf, size_t emailcap,
                       unsigned char *passbuf, size_t passcap,
                       unsigned char *namebuf, size_t namecap,
                       unsigned char *rolebuf, size_t rolecap,
                       unsigned char *googlebuf, size_t googlecap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_by_email, "SELECT id, email, pass_hash, name, role, email_verified_at, created_at, google_id FROM users WHERE email = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_by_email);
    sqlite3_clear_bindings(st_user_by_email);
    sqlite3_bind_text(st_user_by_email, 1, (const char *)email, (int)email_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_user_by_email);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_user_by_email); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_user_by_email); return -2; }
    fill_user_row(st_user_by_email, out, emailbuf, emailcap, passbuf, passcap, namebuf, namecap, rolebuf, rolecap, googlebuf, googlecap, 0, 1, 2, 3, 4, 5, 6, 7);
    sqlite3_reset(st_user_by_email);
    return 0;
}

int shim_user_create(const unsigned char *path, size_t plen,
                     const unsigned char *email, size_t email_len,
                     const unsigned char *pass, size_t pass_len,
                     const unsigned char *name, size_t name_len,
                     const unsigned char *google, size_t google_len,
                     long long email_verified_at,
                     long long created_at, long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_create, "INSERT INTO users(email, pass_hash, name, created_at, google_id, email_verified_at) VALUES(?1, ?2, ?3, ?4, ?5, ?6)") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_create);
    sqlite3_clear_bindings(st_user_create);
    sqlite3_bind_text(st_user_create, 1, (const char *)email, (int)email_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_user_create, 2, (const char *)pass, (int)pass_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_user_create, 3, (const char *)name, (int)name_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_user_create, 4, created_at);
    sqlite3_bind_text(st_user_create, 5, (const char *)google, (int)google_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_user_create, 6, email_verified_at);
    int rc = sqlite3_step(st_user_create);
    sqlite3_reset(st_user_create);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_last_insert_rowid(g_db);
    return 0;
}

int shim_user_by_google_id(const unsigned char *path, size_t plen,
                           const unsigned char *gid, size_t gid_len,
                           long long *out, size_t nout,
                           unsigned char *emailbuf, size_t emailcap,
                           unsigned char *passbuf, size_t passcap,
                           unsigned char *namebuf, size_t namecap,
                           unsigned char *rolebuf, size_t rolecap,
                           unsigned char *googlebuf, size_t googlecap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_by_google, "SELECT id, email, pass_hash, name, role, email_verified_at, created_at, google_id FROM users WHERE google_id = ?1 AND google_id <> ''") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_by_google);
    sqlite3_clear_bindings(st_user_by_google);
    sqlite3_bind_text(st_user_by_google, 1, (const char *)gid, (int)gid_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_user_by_google);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_user_by_google); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_user_by_google); return -2; }
    fill_user_row(st_user_by_google, out, emailbuf, emailcap, passbuf, passcap, namebuf, namecap, rolebuf, rolecap, googlebuf, googlecap, 0, 1, 2, 3, 4, 5, 6, 7);
    sqlite3_reset(st_user_by_google);
    return 0;
}

int shim_user_link_google(const unsigned char *path, size_t plen,
                          const unsigned char *gid, size_t gid_len,
                          long long user_id, long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_link_google, "UPDATE users SET google_id = ?1 WHERE id = ?2 AND google_id = ''") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_link_google);
    sqlite3_clear_bindings(st_user_link_google);
    sqlite3_bind_text(st_user_link_google, 1, (const char *)gid, (int)gid_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_user_link_google, 2, user_id);
    int rc = sqlite3_step(st_user_link_google);
    sqlite3_reset(st_user_link_google);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_session_create(const unsigned char *path, size_t plen,
                        const unsigned char *hash, size_t hash_len,
                        long long user_id, long long created_at, long long expires_at) {
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_session_create, "INSERT INTO sessions(token_hash, user_id, created_at, expires_at) VALUES(?1, ?2, ?3, ?4)") != SQLITE_OK) return -9;
    sqlite3_reset(st_session_create);
    sqlite3_clear_bindings(st_session_create);
    sqlite3_bind_text(st_session_create, 1, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_session_create, 2, user_id);
    sqlite3_bind_int64(st_session_create, 3, created_at);
    sqlite3_bind_int64(st_session_create, 4, expires_at);
    int rc = sqlite3_step(st_session_create);
    sqlite3_reset(st_session_create);
    return (rc == SQLITE_DONE) ? 0 : -4;
}

/* out: [id, created_at, email_len, pass_len, name_len, role_len, verified_at] */
int shim_session_resolve(const unsigned char *path, size_t plen,
                         const unsigned char *hash, size_t hash_len, long long now_ms,
                         long long *out, size_t nout,
                         unsigned char *emailbuf, size_t emailcap,
                         unsigned char *passbuf, size_t passcap,
                         unsigned char *namebuf, size_t namecap,
                         unsigned char *rolebuf, size_t rolecap,
                         unsigned char *googlebuf, size_t googlecap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_session_resolve, "SELECT u.id, u.email, u.pass_hash, u.name, u.role, u.email_verified_at, u.created_at, u.google_id FROM sessions s JOIN users u ON u.id = s.user_id WHERE s.token_hash = ?1 AND s.expires_at > ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_session_resolve);
    sqlite3_clear_bindings(st_session_resolve);
    sqlite3_bind_text(st_session_resolve, 1, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_session_resolve, 2, now_ms);
    int rc = sqlite3_step(st_session_resolve);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_session_resolve); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_session_resolve); return -2; }
    fill_user_row(st_session_resolve, out, emailbuf, emailcap, passbuf, passcap, namebuf, namecap, rolebuf, rolecap, googlebuf, googlecap, 0, 1, 2, 3, 4, 5, 6, 7);
    sqlite3_reset(st_session_resolve);
    return 0;
}

int shim_session_delete(const unsigned char *path, size_t plen,
                        const unsigned char *hash, size_t hash_len,
                        long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_session_delete, "DELETE FROM sessions WHERE token_hash = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_session_delete);
    sqlite3_clear_bindings(st_session_delete);
    sqlite3_bind_text(st_session_delete, 1, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_session_delete);
    sqlite3_reset(st_session_delete);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_todo_count(const unsigned char *path, size_t plen, long long user_id,
                    long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_count, "SELECT COUNT(*) FROM todos WHERE user_id = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_count);
    sqlite3_clear_bindings(st_todo_count);
    sqlite3_bind_int64(st_todo_count, 1, user_id);
    int rc = sqlite3_step(st_todo_count);
    if (rc != SQLITE_ROW) { sqlite3_reset(st_todo_count); return -2; }
    out[0] = sqlite3_column_int64(st_todo_count, 0);
    sqlite3_reset(st_todo_count);
    return 0;
}

/* Count filtered by done state (open-total for headers/stats). */
int shim_todo_count_state(const unsigned char *path, size_t plen, long long user_id,
                          long long done,
                          long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_count_state, "SELECT COUNT(*) FROM todos WHERE user_id = ?1 AND done = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_count_state);
    sqlite3_clear_bindings(st_todo_count_state);
    sqlite3_bind_int64(st_todo_count_state, 1, user_id);
    sqlite3_bind_int64(st_todo_count_state, 2, done);
    int rc = sqlite3_step(st_todo_count_state);
    if (rc != SQLITE_ROW) { sqlite3_reset(st_todo_count_state); return -2; }
    out[0] = sqlite3_column_int64(st_todo_count_state, 0);
    sqlite3_reset(st_todo_count_state);
    return 0;
}

/* Flat paginated list, newest first (fondasi-rust list_page parity):
   vals quadruples [id, done, created_at, title_len]; names concat.
   out: [rows, names_used, names_needed_total, truncated]. */
int shim_todo_list_flat(const unsigned char *path, size_t plen, long long user_id,
                        long long limit, long long offset,
                        long long *vals, size_t nvals,
                        unsigned char *names, size_t namecap,
                        long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_list, "SELECT id, title, done, created_at FROM todos WHERE user_id = ?1 ORDER BY id DESC LIMIT ?2 OFFSET ?3") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_list);
    sqlite3_clear_bindings(st_todo_list);
    sqlite3_bind_int64(st_todo_list, 1, user_id);
    sqlite3_bind_int64(st_todo_list, 2, limit);
    sqlite3_bind_int64(st_todo_list, 3, offset);
    size_t rows = 0, used = 0, needed = 0;
    int truncated = 0;
    int rc;
    while ((rc = sqlite3_step(st_todo_list)) == SQLITE_ROW) {
        const unsigned char *txt = sqlite3_column_text(st_todo_list, 1);
        int nbytes = sqlite3_column_bytes(st_todo_list, 1);
        needed += nbytes;
        if (rows + 1 > nvals / 4 || used + nbytes > namecap) { truncated = 1; continue; }
        vals[rows * 4 + 0] = sqlite3_column_int64(st_todo_list, 0);
        vals[rows * 4 + 1] = sqlite3_column_int64(st_todo_list, 2);
        vals[rows * 4 + 2] = sqlite3_column_int64(st_todo_list, 3);
        vals[rows * 4 + 3] = nbytes;
        memcpy(names + used, txt, nbytes);
        used += nbytes;
        rows++;
    }
    sqlite3_reset(st_todo_list);
    out[0] = (long long)rows;
    out[1] = (long long)used;
    out[2] = (long long)needed;
    out[3] = truncated;
    return (rc == SQLITE_DONE || rows > 0) ? (int)rows : -3;
}

/* out: [id, done, created_at, title_len] */
int shim_todo_find(const unsigned char *path, size_t plen, long long id, long long user_id,
                   long long *out, size_t nout,
                   unsigned char *titlebuf, size_t titlecap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_find, "SELECT id, title, done, created_at FROM todos WHERE id = ?1 AND user_id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_find);
    sqlite3_clear_bindings(st_todo_find);
    sqlite3_bind_int64(st_todo_find, 1, id);
    sqlite3_bind_int64(st_todo_find, 2, user_id);
    int rc = sqlite3_step(st_todo_find);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_todo_find); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_todo_find); return -2; }
    out[0] = sqlite3_column_int64(st_todo_find, 0);
    out[1] = sqlite3_column_int64(st_todo_find, 2);
    out[2] = sqlite3_column_int64(st_todo_find, 3);
    copy_text(st_todo_find, 1, titlebuf, titlecap, &out[3]);
    sqlite3_reset(st_todo_find);
    return 0;
}

int shim_todo_create(const unsigned char *path, size_t plen,
                     const unsigned char *title, size_t title_len,
                     long long user_id, long long created_at,
                     long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_create, "INSERT INTO todos(user_id, title, created_at) VALUES(?1, ?2, ?3)") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_create);
    sqlite3_clear_bindings(st_todo_create);
    sqlite3_bind_int64(st_todo_create, 1, user_id);
    sqlite3_bind_text(st_todo_create, 2, (const char *)title, (int)title_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_todo_create, 3, created_at);
    int rc = sqlite3_step(st_todo_create);
    sqlite3_reset(st_todo_create);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_last_insert_rowid(g_db);
    return 0;
}

int shim_todo_set_done(const unsigned char *path, size_t plen,
                       long long id, long long user_id, long long done,
                       long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_set_done, "UPDATE todos SET done = ?1 WHERE id = ?2 AND user_id = ?3") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_set_done);
    sqlite3_clear_bindings(st_todo_set_done);
    sqlite3_bind_int64(st_todo_set_done, 1, done);
    sqlite3_bind_int64(st_todo_set_done, 2, id);
    sqlite3_bind_int64(st_todo_set_done, 3, user_id);
    int rc = sqlite3_step(st_todo_set_done);
    sqlite3_reset(st_todo_set_done);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_todo_delete(const unsigned char *path, size_t plen,
                     long long id, long long user_id,
                     long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_delete, "DELETE FROM todos WHERE id = ?1 AND user_id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_delete);
    sqlite3_clear_bindings(st_todo_delete);
    sqlite3_bind_int64(st_todo_delete, 1, id);
    sqlite3_bind_int64(st_todo_delete, 2, user_id);
    int rc = sqlite3_step(st_todo_delete);
    sqlite3_reset(st_todo_delete);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

/* out: [changes] */
int shim_user_update_name(const unsigned char *path, size_t plen,
                          long long user_id,
                          const unsigned char *name, size_t name_len,
                          long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_update_name, "UPDATE users SET name = ?1 WHERE id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_update_name);
    sqlite3_clear_bindings(st_user_update_name);
    sqlite3_bind_text(st_user_update_name, 1, (const char *)name, (int)name_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_user_update_name, 2, user_id);
    int rc = sqlite3_step(st_user_update_name);
    sqlite3_reset(st_user_update_name);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_user_update_password(const unsigned char *path, size_t plen,
                              long long user_id,
                              const unsigned char *pass, size_t pass_len,
                              long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_update_password, "UPDATE users SET pass_hash = ?1 WHERE id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_update_password);
    sqlite3_clear_bindings(st_user_update_password);
    sqlite3_bind_text(st_user_update_password, 1, (const char *)pass, (int)pass_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_user_update_password, 2, user_id);
    int rc = sqlite3_step(st_user_update_password);
    sqlite3_reset(st_user_update_password);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_user_count_all(const unsigned char *path, size_t plen,
                        long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_count_all, "SELECT COUNT(*) FROM users") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_count_all);
    sqlite3_clear_bindings(st_user_count_all);
    int rc = sqlite3_step(st_user_count_all);
    if (rc != SQLITE_ROW) { sqlite3_reset(st_user_count_all); return -2; }
    out[0] = sqlite3_column_int64(st_user_count_all, 0);
    sqlite3_reset(st_user_count_all);
    return 0;
}

/* Recent users, newest first (admin list). vals quintuples
   [id, verified_at, created_at, email_len, role_len]; emails and roles
   concatenated into their own buffers.
   out: [rows, emails_used, emails_needed, roles_used, roles_needed, truncated] */
int shim_users_recent_flat(const unsigned char *path, size_t plen, long long limit,
                           long long *vals, size_t nvals,
                           unsigned char *emails, size_t emailcap,
                           unsigned char *roles, size_t rolecap,
                           long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_users_recent, "SELECT id, email, role, email_verified_at, created_at FROM users ORDER BY id DESC LIMIT ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_users_recent);
    sqlite3_clear_bindings(st_users_recent);
    sqlite3_bind_int64(st_users_recent, 1, limit);
    size_t rows = 0, eused = 0, eneed = 0, rused = 0, rneed = 0;
    int truncated = 0;
    int rc;
    while ((rc = sqlite3_step(st_users_recent)) == SQLITE_ROW) {
        const unsigned char *etxt = sqlite3_column_text(st_users_recent, 1);
        int en = sqlite3_column_bytes(st_users_recent, 1);
        const unsigned char *rtxt = sqlite3_column_text(st_users_recent, 2);
        int rn = sqlite3_column_bytes(st_users_recent, 2);
        eneed += en;
        rneed += rn;
        if (rows + 1 > nvals / 5 || eused + en > emailcap || rused + rn > rolecap) { truncated = 1; continue; }
        vals[rows * 5 + 0] = sqlite3_column_int64(st_users_recent, 0);
        vals[rows * 5 + 1] = sqlite3_column_int64(st_users_recent, 3);
        vals[rows * 5 + 2] = sqlite3_column_int64(st_users_recent, 4);
        vals[rows * 5 + 3] = en;
        vals[rows * 5 + 4] = rn;
        if (en > 0) memcpy(emails + eused, etxt, en);
        eused += en;
        if (rn > 0) memcpy(roles + rused, rtxt, rn);
        rused += rn;
        rows++;
    }
    sqlite3_reset(st_users_recent);
    out[0] = (long long)rows;
    out[1] = (long long)eused;
    out[2] = (long long)eneed;
    out[3] = (long long)rused;
    out[4] = (long long)rneed;
    out[5] = truncated;
    return (rc == SQLITE_DONE || rows > 0) ? (int)rows : -3;
}

/* Delete every session of a user except one hash ("" except = all):
   password change revokes other sessions (fondasi-rust parity). */
int shim_session_delete_user(const unsigned char *path, size_t plen,
                             long long user_id,
                             const unsigned char *except_hash, size_t except_len,
                             long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_session_delete_user, "DELETE FROM sessions WHERE user_id = ?1 AND token_hash != ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_session_delete_user);
    sqlite3_clear_bindings(st_session_delete_user);
    sqlite3_bind_int64(st_session_delete_user, 1, user_id);
    sqlite3_bind_text(st_session_delete_user, 2, (const char *)except_hash, (int)except_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_session_delete_user);
    sqlite3_reset(st_session_delete_user);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_todo_set_title(const unsigned char *path, size_t plen,
                        long long id, long long user_id,
                        const unsigned char *title, size_t title_len,
                        long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_todo_set_title, "UPDATE todos SET title = ?1 WHERE id = ?2 AND user_id = ?3") != SQLITE_OK) return -9;
    sqlite3_reset(st_todo_set_title);
    sqlite3_clear_bindings(st_todo_set_title);
    sqlite3_bind_text(st_todo_set_title, 1, (const char *)title, (int)title_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_todo_set_title, 2, id);
    sqlite3_bind_int64(st_todo_set_title, 3, user_id);
    int rc = sqlite3_step(st_todo_set_title);
    sqlite3_reset(st_todo_set_title);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_note_create(const unsigned char *path, size_t plen,
                     long long user_id,
                     const unsigned char *title, size_t title_len,
                     const unsigned char *body, size_t body_len,
                     long long created_at,
                     long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_note_create, "INSERT INTO notes(user_id, title, body, created_at) VALUES(?1, ?2, ?3, ?4)") != SQLITE_OK) return -9;
    sqlite3_reset(st_note_create);
    sqlite3_clear_bindings(st_note_create);
    sqlite3_bind_int64(st_note_create, 1, user_id);
    sqlite3_bind_text(st_note_create, 2, (const char *)title, (int)title_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_note_create, 3, (const char *)body, (int)body_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_note_create, 4, created_at);
    int rc = sqlite3_step(st_note_create);
    sqlite3_reset(st_note_create);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_last_insert_rowid(g_db);
    return 0;
}

/* out: [id, created_at, title_len, body_len] */
int shim_note_find(const unsigned char *path, size_t plen,
                   long long id, long long user_id,
                   long long *out, size_t nout,
                   unsigned char *titlebuf, size_t titlecap,
                   unsigned char *bodybuf, size_t bodycap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_note_find, "SELECT id, title, body, created_at FROM notes WHERE id = ?1 AND user_id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_note_find);
    sqlite3_clear_bindings(st_note_find);
    sqlite3_bind_int64(st_note_find, 1, id);
    sqlite3_bind_int64(st_note_find, 2, user_id);
    int rc = sqlite3_step(st_note_find);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_note_find); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_note_find); return -2; }
    out[0] = sqlite3_column_int64(st_note_find, 0);
    out[1] = sqlite3_column_int64(st_note_find, 3);
    copy_text(st_note_find, 1, titlebuf, titlecap, &out[2]);
    copy_text(st_note_find, 2, bodybuf, bodycap, &out[3]);
    sqlite3_reset(st_note_find);
    return 0;
}

/* vals quadruples [id, created_at, title_len, body_len]; titles and
   bodies concatenated into their own buffers.
   out: [rows, titles_used, titles_needed, bodies_used, bodies_needed, truncated] */
int shim_note_list_flat(const unsigned char *path, size_t plen, long long user_id,
                        long long limit, long long offset,
                        long long *vals, size_t nvals,
                        unsigned char *titles, size_t titlecap,
                        unsigned char *bodies, size_t bodycap,
                        long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_note_list, "SELECT id, title, body, created_at FROM notes WHERE user_id = ?1 ORDER BY id DESC LIMIT ?2 OFFSET ?3") != SQLITE_OK) return -9;
    sqlite3_reset(st_note_list);
    sqlite3_clear_bindings(st_note_list);
    sqlite3_bind_int64(st_note_list, 1, user_id);
    sqlite3_bind_int64(st_note_list, 2, limit);
    sqlite3_bind_int64(st_note_list, 3, offset);
    size_t rows = 0, tused = 0, tneed = 0, bused = 0, bneed = 0;
    int truncated = 0;
    int rc;
    while ((rc = sqlite3_step(st_note_list)) == SQLITE_ROW) {
        const unsigned char *ttxt = sqlite3_column_text(st_note_list, 1);
        int tn = sqlite3_column_bytes(st_note_list, 1);
        const unsigned char *btxt = sqlite3_column_text(st_note_list, 2);
        int bn = sqlite3_column_bytes(st_note_list, 2);
        tneed += tn;
        bneed += bn;
        if (rows + 1 > nvals / 4 || tused + tn > titlecap || bused + bn > bodycap) { truncated = 1; continue; }
        vals[rows * 4 + 0] = sqlite3_column_int64(st_note_list, 0);
        vals[rows * 4 + 1] = sqlite3_column_int64(st_note_list, 3);
        vals[rows * 4 + 2] = tn;
        vals[rows * 4 + 3] = bn;
        if (tn > 0) memcpy(titles + tused, ttxt, tn);
        tused += tn;
        if (bn > 0) memcpy(bodies + bused, btxt, bn);
        bused += bn;
        rows++;
    }
    sqlite3_reset(st_note_list);
    out[0] = (long long)rows;
    out[1] = (long long)tused;
    out[2] = (long long)tneed;
    out[3] = (long long)bused;
    out[4] = (long long)bneed;
    out[5] = truncated;
    return (rc == SQLITE_DONE || rows > 0) ? (int)rows : -3;
}

int shim_note_count(const unsigned char *path, size_t plen, long long user_id,
                    long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_note_count, "SELECT COUNT(*) FROM notes WHERE user_id = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_note_count);
    sqlite3_clear_bindings(st_note_count);
    sqlite3_bind_int64(st_note_count, 1, user_id);
    int rc = sqlite3_step(st_note_count);
    if (rc != SQLITE_ROW) { sqlite3_reset(st_note_count); return -2; }
    out[0] = sqlite3_column_int64(st_note_count, 0);
    sqlite3_reset(st_note_count);
    return 0;
}

int shim_note_update(const unsigned char *path, size_t plen,
                     long long id, long long user_id,
                     const unsigned char *title, size_t title_len,
                     const unsigned char *body, size_t body_len,
                     long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_note_update, "UPDATE notes SET title = ?1, body = ?2 WHERE id = ?3 AND user_id = ?4") != SQLITE_OK) return -9;
    sqlite3_reset(st_note_update);
    sqlite3_clear_bindings(st_note_update);
    sqlite3_bind_text(st_note_update, 1, (const char *)title, (int)title_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_note_update, 2, (const char *)body, (int)body_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_note_update, 3, id);
    sqlite3_bind_int64(st_note_update, 4, user_id);
    int rc = sqlite3_step(st_note_update);
    sqlite3_reset(st_note_update);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_note_delete(const unsigned char *path, size_t plen,
                     long long id, long long user_id,
                     long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_note_delete, "DELETE FROM notes WHERE id = ?1 AND user_id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_note_delete);
    sqlite3_clear_bindings(st_note_delete);
    sqlite3_bind_int64(st_note_delete, 1, id);
    sqlite3_bind_int64(st_note_delete, 2, user_id);
    int rc = sqlite3_step(st_note_delete);
    sqlite3_reset(st_note_delete);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_token_create(const unsigned char *path, size_t plen,
                      long long user_id,
                      const unsigned char *name, size_t name_len,
                      const unsigned char *hash, size_t hash_len,
                      const unsigned char *suffix, size_t suffix_len,
                      long long created_at,
                      long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_token_create, "INSERT INTO api_tokens(user_id, name, token_hash, key_suffix, created_at) VALUES(?1, ?2, ?3, ?4, ?5)") != SQLITE_OK) return -9;
    sqlite3_reset(st_token_create);
    sqlite3_clear_bindings(st_token_create);
    sqlite3_bind_int64(st_token_create, 1, user_id);
    sqlite3_bind_text(st_token_create, 2, (const char *)name, (int)name_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_token_create, 3, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_token_create, 4, (const char *)suffix, (int)suffix_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_token_create, 5, created_at);
    int rc = sqlite3_step(st_token_create);
    sqlite3_reset(st_token_create);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_last_insert_rowid(g_db);
    return 0;
}

/* out: [id, user_id, last_used_at, created_at, name_len, suffix_len] */
int shim_token_by_hash(const unsigned char *path, size_t plen,
                       const unsigned char *hash, size_t hash_len,
                       long long *out, size_t nout,
                       unsigned char *namebuf, size_t namecap,
                       unsigned char *suffixbuf, size_t suffixcap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_token_by_hash, "SELECT id, user_id, name, key_suffix, created_at, last_used_at FROM api_tokens WHERE token_hash = ?1 AND revoked_at = 0") != SQLITE_OK) return -9;
    sqlite3_reset(st_token_by_hash);
    sqlite3_clear_bindings(st_token_by_hash);
    sqlite3_bind_text(st_token_by_hash, 1, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_token_by_hash);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_token_by_hash); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_token_by_hash); return -2; }
    out[0] = sqlite3_column_int64(st_token_by_hash, 0);
    out[1] = sqlite3_column_int64(st_token_by_hash, 1);
    out[2] = sqlite3_column_int64(st_token_by_hash, 5);
    out[3] = sqlite3_column_int64(st_token_by_hash, 4);
    copy_text(st_token_by_hash, 2, namebuf, namecap, &out[4]);
    copy_text(st_token_by_hash, 3, suffixbuf, suffixcap, &out[5]);
    sqlite3_reset(st_token_by_hash);
    return 0;
}

/* vals quintuples [id, last_used_at, created_at, name_len, suffix_len];
   names and suffixes in their own buffers.
   out: [rows, names_used, names_needed, suffixes_used, suffixes_needed, truncated] */
int shim_token_list_flat(const unsigned char *path, size_t plen, long long user_id,
                         long long *vals, size_t nvals,
                         unsigned char *names, size_t namecap,
                         unsigned char *suffixes, size_t suffixcap,
                         long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_token_list, "SELECT id, name, key_suffix, created_at, last_used_at FROM api_tokens WHERE user_id = ?1 AND revoked_at = 0 ORDER BY id DESC") != SQLITE_OK) return -9;
    sqlite3_reset(st_token_list);
    sqlite3_clear_bindings(st_token_list);
    sqlite3_bind_int64(st_token_list, 1, user_id);
    size_t rows = 0, nused = 0, nneed = 0, sused = 0, sneed = 0;
    int truncated = 0;
    int rc;
    while ((rc = sqlite3_step(st_token_list)) == SQLITE_ROW) {
        const unsigned char *ntxt = sqlite3_column_text(st_token_list, 1);
        int nn = sqlite3_column_bytes(st_token_list, 1);
        const unsigned char *stxt = sqlite3_column_text(st_token_list, 2);
        int sn = sqlite3_column_bytes(st_token_list, 2);
        nneed += nn;
        sneed += sn;
        if (rows + 1 > nvals / 5 || nused + nn > namecap || sused + sn > suffixcap) { truncated = 1; continue; }
        vals[rows * 5 + 0] = sqlite3_column_int64(st_token_list, 0);
        vals[rows * 5 + 1] = sqlite3_column_int64(st_token_list, 4);
        vals[rows * 5 + 2] = sqlite3_column_int64(st_token_list, 3);
        vals[rows * 5 + 3] = nn;
        vals[rows * 5 + 4] = sn;
        if (nn > 0) memcpy(names + nused, ntxt, nn);
        nused += nn;
        if (sn > 0) memcpy(suffixes + sused, stxt, sn);
        sused += sn;
        rows++;
    }
    sqlite3_reset(st_token_list);
    out[0] = (long long)rows;
    out[1] = (long long)nused;
    out[2] = (long long)nneed;
    out[3] = (long long)sused;
    out[4] = (long long)sneed;
    out[5] = truncated;
    return (rc == SQLITE_DONE || rows > 0) ? (int)rows : -3;
}

int shim_token_revoke(const unsigned char *path, size_t plen,
                      long long id, long long user_id, long long now,
                      long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_token_revoke, "UPDATE api_tokens SET revoked_at = ?1 WHERE id = ?2 AND user_id = ?3 AND revoked_at = 0") != SQLITE_OK) return -9;
    sqlite3_reset(st_token_revoke);
    sqlite3_clear_bindings(st_token_revoke);
    sqlite3_bind_int64(st_token_revoke, 1, now);
    sqlite3_bind_int64(st_token_revoke, 2, id);
    sqlite3_bind_int64(st_token_revoke, 3, user_id);
    int rc = sqlite3_step(st_token_revoke);
    sqlite3_reset(st_token_revoke);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_token_touch(const unsigned char *path, size_t plen,
                     long long id, long long now,
                     long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_token_touch, "UPDATE api_tokens SET last_used_at = ?1 WHERE id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_token_touch);
    sqlite3_clear_bindings(st_token_touch);
    sqlite3_bind_int64(st_token_touch, 1, now);
    sqlite3_bind_int64(st_token_touch, 2, id);
    int rc = sqlite3_step(st_token_touch);
    sqlite3_reset(st_token_touch);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_device_create(const unsigned char *path, size_t plen,
                       const unsigned char *hash, size_t hash_len,
                       const unsigned char *code, size_t code_len,
                       const unsigned char *name, size_t name_len,
                       const unsigned char *ip, size_t ip_len,
                       const unsigned char *ua, size_t ua_len,
                       long long expires_at, long long created_at,
                       long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_create, "INSERT INTO device_codes(device_code_hash, user_code, client_name, client_ip, user_agent, expires_at, created_at) VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7)") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_create);
    sqlite3_clear_bindings(st_device_create);
    sqlite3_bind_text(st_device_create, 1, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_device_create, 2, (const char *)code, (int)code_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_device_create, 3, (const char *)name, (int)name_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_device_create, 4, (const char *)ip, (int)ip_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_device_create, 5, (const char *)ua, (int)ua_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_device_create, 6, expires_at);
    sqlite3_bind_int64(st_device_create, 7, created_at);
    int rc = sqlite3_step(st_device_create);
    sqlite3_reset(st_device_create);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_last_insert_rowid(g_db);
    return 0;
}

/* Shared device row reader. out: [id, user_id, last_polled_at,
   expires_at, created_at, code_len, name_len, ip_len, ua_len, status_len] */
static int device_row(sqlite3_stmt *st, long long *out,
                      unsigned char *codebuf, size_t codecap,
                      unsigned char *namebuf, size_t namecap,
                      unsigned char *ipbuf, size_t ipcap,
                      unsigned char *uabuf, size_t uacap,
                      unsigned char *statusbuf, size_t statuscap) {
    out[0] = sqlite3_column_int64(st, 0);
    out[1] = sqlite3_column_int64(st, 1);
    out[2] = sqlite3_column_int64(st, 2);
    out[3] = sqlite3_column_int64(st, 3);
    out[4] = sqlite3_column_int64(st, 4);
    copy_text(st, 5, codebuf, codecap, &out[5]);
    copy_text(st, 6, namebuf, namecap, &out[6]);
    copy_text(st, 7, ipbuf, ipcap, &out[7]);
    copy_text(st, 8, uabuf, uacap, &out[8]);
    copy_text(st, 9, statusbuf, statuscap, &out[9]);
    return 0;
}

#define DEVICE_COLS "id, user_id, last_polled_at, expires_at, created_at, user_code, client_name, client_ip, user_agent, status"

int shim_device_by_hash(const unsigned char *path, size_t plen,
                        const unsigned char *hash, size_t hash_len,
                        long long *out, size_t nout,
                        unsigned char *codebuf, size_t codecap,
                        unsigned char *namebuf, size_t namecap,
                        unsigned char *ipbuf, size_t ipcap,
                        unsigned char *uabuf, size_t uacap,
                        unsigned char *statusbuf, size_t statuscap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_by_hash, "SELECT " DEVICE_COLS " FROM device_codes WHERE device_code_hash = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_by_hash);
    sqlite3_clear_bindings(st_device_by_hash);
    sqlite3_bind_text(st_device_by_hash, 1, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_device_by_hash);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_device_by_hash); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_device_by_hash); return -2; }
    device_row(st_device_by_hash, out, codebuf, codecap, namebuf, namecap, ipbuf, ipcap, uabuf, uacap, statusbuf, statuscap);
    sqlite3_reset(st_device_by_hash);
    return 0;
}

int shim_device_by_user_code(const unsigned char *path, size_t plen,
                             const unsigned char *code, size_t code_len,
                             long long *out, size_t nout,
                             unsigned char *codebuf, size_t codecap,
                             unsigned char *namebuf, size_t namecap,
                             unsigned char *ipbuf, size_t ipcap,
                             unsigned char *uabuf, size_t uacap,
                             unsigned char *statusbuf, size_t statuscap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_by_user_code, "SELECT " DEVICE_COLS " FROM device_codes WHERE user_code = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_by_user_code);
    sqlite3_clear_bindings(st_device_by_user_code);
    sqlite3_bind_text(st_device_by_user_code, 1, (const char *)code, (int)code_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_device_by_user_code);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_device_by_user_code); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_device_by_user_code); return -2; }
    device_row(st_device_by_user_code, out, codebuf, codecap, namebuf, namecap, ipbuf, ipcap, uabuf, uacap, statusbuf, statuscap);
    sqlite3_reset(st_device_by_user_code);
    return 0;
}

int shim_device_approve(const unsigned char *path, size_t plen,
                        long long id, long long user_id,
                        const unsigned char *key, size_t key_len,
                        long long now,
                        long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_approve, "UPDATE device_codes SET status = 'approved', user_id = ?1, pending_key = ?2 WHERE id = ?3 AND status = 'pending' AND expires_at >= ?4") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_approve);
    sqlite3_clear_bindings(st_device_approve);
    sqlite3_bind_int64(st_device_approve, 1, user_id);
    sqlite3_bind_text(st_device_approve, 2, (const char *)key, (int)key_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_device_approve, 3, id);
    sqlite3_bind_int64(st_device_approve, 4, now);
    int rc = sqlite3_step(st_device_approve);
    sqlite3_reset(st_device_approve);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_device_deny(const unsigned char *path, size_t plen,
                     long long id,
                     long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_deny, "UPDATE device_codes SET status = 'denied', pending_key = NULL WHERE id = ?1 AND status = 'pending'") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_deny);
    sqlite3_clear_bindings(st_device_deny);
    sqlite3_bind_int64(st_device_deny, 1, id);
    int rc = sqlite3_step(st_device_deny);
    sqlite3_reset(st_device_deny);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

/* out: [key_len]; rc 1 = no parked key. */
int shim_device_pending(const unsigned char *path, size_t plen,
                        long long id,
                        long long *out, size_t nout,
                        unsigned char *keybuf, size_t keycap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_pending, "SELECT pending_key FROM device_codes WHERE id = ?1 AND status = 'approved'") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_pending);
    sqlite3_clear_bindings(st_device_pending);
    sqlite3_bind_int64(st_device_pending, 1, id);
    int rc = sqlite3_step(st_device_pending);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_device_pending); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_device_pending); return -2; }
    if (sqlite3_column_type(st_device_pending, 0) == SQLITE_NULL) { sqlite3_reset(st_device_pending); return 1; }
    copy_text(st_device_pending, 0, keybuf, keycap, &out[0]);
    sqlite3_reset(st_device_pending);
    return 0;
}

int shim_device_consume_clear(const unsigned char *path, size_t plen,
                              long long id,
                              long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_consume_clear, "UPDATE device_codes SET status = 'consumed', pending_key = NULL WHERE id = ?1 AND status = 'approved'") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_consume_clear);
    sqlite3_clear_bindings(st_device_consume_clear);
    sqlite3_bind_int64(st_device_consume_clear, 1, id);
    int rc = sqlite3_step(st_device_consume_clear);
    sqlite3_reset(st_device_consume_clear);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_device_mark_polled(const unsigned char *path, size_t plen,
                            long long id, long long now,
                            long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_mark_polled, "UPDATE device_codes SET last_polled_at = ?1 WHERE id = ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_mark_polled);
    sqlite3_clear_bindings(st_device_mark_polled);
    sqlite3_bind_int64(st_device_mark_polled, 1, now);
    sqlite3_bind_int64(st_device_mark_polled, 2, id);
    int rc = sqlite3_step(st_device_mark_polled);
    sqlite3_reset(st_device_mark_polled);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_device_delete(const unsigned char *path, size_t plen,
                       long long id,
                       long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_delete, "DELETE FROM device_codes WHERE id = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_delete);
    sqlite3_clear_bindings(st_device_delete);
    sqlite3_bind_int64(st_device_delete, 1, id);
    int rc = sqlite3_step(st_device_delete);
    sqlite3_reset(st_device_delete);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_device_purge(const unsigned char *path, size_t plen,
                      long long now,
                      long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_device_purge, "DELETE FROM device_codes WHERE expires_at < ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_device_purge);
    sqlite3_clear_bindings(st_device_purge);
    sqlite3_bind_int64(st_device_purge, 1, now);
    int rc = sqlite3_step(st_device_purge);
    sqlite3_reset(st_device_purge);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_changes(g_db);
    return 0;
}

int shim_migration_insert(const unsigned char *path, size_t plen,
                          long long version, const unsigned char *name, size_t name_len,
                          const unsigned char *checksum, size_t checksum_len) {
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    sqlite3_stmt *st;
    if (sqlite3_prepare_v2(g_db,
            "INSERT INTO schema_migrations(version, name, checksum) VALUES(?1, ?2, ?3)",
            -1, &st, 0) != SQLITE_OK) return -2;
    sqlite3_bind_int64(st, 1, version);
    sqlite3_bind_text(st, 2, (const char *)name, (int)name_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, (const char *)checksum, (int)checksum_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? 0 : -4;
}

int shim_begin(const unsigned char *path, size_t plen) {
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    return sqlite3_exec(g_db, "BEGIN IMMEDIATE", 0, 0, 0);
}

int shim_commit(const unsigned char *path, size_t plen) {
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    return sqlite3_exec(g_db, "COMMIT", 0, 0, 0);
}

int shim_rollback(const unsigned char *path, size_t plen) {
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    return sqlite3_exec(g_db, "ROLLBACK", 0, 0, 0);
}
