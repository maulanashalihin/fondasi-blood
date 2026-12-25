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

static void close_current(void) {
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

/* out: [id, created_at, email_len, pass_len] */
int shim_user_by_email(const unsigned char *path, size_t plen,
                       const unsigned char *email, size_t email_len,
                       long long *out, size_t nout,
                       unsigned char *emailbuf, size_t emailcap,
                       unsigned char *passbuf, size_t passcap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_by_email, "SELECT id, email, pass_hash, created_at FROM users WHERE email = ?1") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_by_email);
    sqlite3_clear_bindings(st_user_by_email);
    sqlite3_bind_text(st_user_by_email, 1, (const char *)email, (int)email_len, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st_user_by_email);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_user_by_email); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_user_by_email); return -2; }
    out[0] = sqlite3_column_int64(st_user_by_email, 0);
    out[1] = sqlite3_column_int64(st_user_by_email, 3);
    copy_text(st_user_by_email, 1, emailbuf, emailcap, &out[2]);
    copy_text(st_user_by_email, 2, passbuf, passcap, &out[3]);
    sqlite3_reset(st_user_by_email);
    return 0;
}

int shim_user_create(const unsigned char *path, size_t plen,
                     const unsigned char *email, size_t email_len,
                     const unsigned char *pass, size_t pass_len,
                     long long created_at, long long *out, size_t nout) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_user_create, "INSERT INTO users(email, pass_hash, created_at) VALUES(?1, ?2, ?3)") != SQLITE_OK) return -9;
    sqlite3_reset(st_user_create);
    sqlite3_clear_bindings(st_user_create);
    sqlite3_bind_text(st_user_create, 1, (const char *)email, (int)email_len, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_user_create, 2, (const char *)pass, (int)pass_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_user_create, 3, created_at);
    int rc = sqlite3_step(st_user_create);
    sqlite3_reset(st_user_create);
    if (rc != SQLITE_DONE) return -4;
    out[0] = sqlite3_last_insert_rowid(g_db);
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

/* out: [id, created_at, email_len, pass_len] */
int shim_session_resolve(const unsigned char *path, size_t plen,
                         const unsigned char *hash, size_t hash_len, long long now_ms,
                         long long *out, size_t nout,
                         unsigned char *emailbuf, size_t emailcap,
                         unsigned char *passbuf, size_t passcap) {
    (void)nout;
    if (ensure_open(path, plen) != SQLITE_OK) return -5;
    if (prep(&st_session_resolve, "SELECT u.id, u.email, u.pass_hash, u.created_at FROM sessions s JOIN users u ON u.id = s.user_id WHERE s.token_hash = ?1 AND s.expires_at > ?2") != SQLITE_OK) return -9;
    sqlite3_reset(st_session_resolve);
    sqlite3_clear_bindings(st_session_resolve);
    sqlite3_bind_text(st_session_resolve, 1, (const char *)hash, (int)hash_len, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st_session_resolve, 2, now_ms);
    int rc = sqlite3_step(st_session_resolve);
    if (rc == SQLITE_DONE) { sqlite3_reset(st_session_resolve); return 1; }
    if (rc != SQLITE_ROW) { sqlite3_reset(st_session_resolve); return -2; }
    out[0] = sqlite3_column_int64(st_session_resolve, 0);
    out[1] = sqlite3_column_int64(st_session_resolve, 3);
    copy_text(st_session_resolve, 1, emailbuf, emailcap, &out[2]);
    copy_text(st_session_resolve, 2, passbuf, passcap, &out[3]);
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
