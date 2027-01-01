#include "db.hpp"
#include "config.hpp"

#include <glib.h>

static const char* kSchemaSql = R"SQL(
CREATE TABLE IF NOT EXISTS bookmarks (
    url TEXT PRIMARY KEY,
    title TEXT NOT NULL,
    created_at INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS idx_bookmarks_created ON bookmarks(created_at DESC);

CREATE TABLE IF NOT EXISTS history (
    url TEXT PRIMARY KEY,
    title TEXT NOT NULL,
    visited_at INTEGER NOT NULL DEFAULT 0,
    visits INTEGER NOT NULL DEFAULT 1
);
CREATE INDEX IF NOT EXISTS idx_history_visited ON history(visited_at DESC);

CREATE TABLE IF NOT EXISTS search_index (
    url TEXT PRIMARY KEY,
    title TEXT NOT NULL,
    snippet TEXT NOT NULL DEFAULT '',
    keywords TEXT NOT NULL DEFAULT '',
    visits INTEGER NOT NULL DEFAULT 0,
    last_seen INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS idx_search_visits ON search_index(visits DESC, last_seen DESC);

CREATE TABLE IF NOT EXISTS adblock_whitelist (domain TEXT PRIMARY KEY);
CREATE TABLE IF NOT EXISTS downloads (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    url TEXT NOT NULL,
    filename TEXT NOT NULL,
    dest_path TEXT NOT NULL,
    received_bytes INTEGER NOT NULL DEFAULT 0,
    total_bytes INTEGER NOT NULL DEFAULT -1,
    status INTEGER NOT NULL DEFAULT 0,
    error TEXT NOT NULL DEFAULT ''
);
)SQL";

bool db_open(AppDatabase& db) {
    if (db.handle) return true;
    db.path = get_config_dir() + "/sasybrowser.db";
    if (sqlite3_open(db.path.c_str(), &db.handle) != SQLITE_OK) {
        g_warning("SQLite open failed: %s", db.handle ? sqlite3_errmsg(db.handle) : "unknown");
        db_close(db);
        return false;
    }
    sqlite3_busy_timeout(db.handle, 3000);
    db_exec(db, "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");
    return db_exec(db, kSchemaSql);
}

void db_close(AppDatabase& db) {
    if (db.handle) {
        sqlite3_close(db.handle);
        db.handle = nullptr;
    }
}

bool db_exec(AppDatabase& db, const char* sql) {
    if (!db.handle) return false;
    char* err = nullptr;
    int rc = sqlite3_exec(db.handle, sql, nullptr, nullptr, &err);
    if (rc != SQLITE_OK) {
        g_warning("SQLite error: %s", err ? err : sqlite3_errmsg(db.handle));
        sqlite3_free(err);
        return false;
    }
    return true;
}

std::string db_col_text(sqlite3_stmt* stmt, int col) {
    const unsigned char* txt = sqlite3_column_text(stmt, col);
    return txt ? reinterpret_cast<const char*>(txt) : "";
}

int db_count_rows(AppDatabase& db, const char* table_name) {
    if (!db.handle) return 0;
    std::string sql = std::string("SELECT COUNT(*) FROM ") + table_name + ";";
    sqlite3_stmt* stmt = nullptr;
    int count = 0;
    if (sqlite3_prepare_v2(db.handle, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) count = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return count;
}
