#include "session.hpp"

void init_session_table(AppDatabase& db) {
    db_exec(db, "CREATE TABLE IF NOT EXISTS session_tabs ("
                "idx INTEGER PRIMARY KEY, "
                "url TEXT NOT NULL, "
                "title TEXT NOT NULL, "
                "incognito INTEGER NOT NULL DEFAULT 0, "
                "is_mini INTEGER NOT NULL DEFAULT 1); DELETE FROM session_tabs WHERE url='sasy://home';");
}

void save_current_session(AppDatabase& db, const std::vector<SavedTab>& tabs) {
    if (!db.handle) return;
    db_exec(db, "DELETE FROM session_tabs;");
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "INSERT INTO session_tabs(idx, url, title, incognito, is_mini) VALUES(?,?,?,?,?);",
            -1, &stmt, nullptr) == SQLITE_OK) {
        for (const auto& t : tabs) {
            if (t.incognito) continue; // Privacy: never save incognito tabs to disk!
            sqlite3_reset(stmt);
            sqlite3_bind_int(stmt, 1, t.idx);
            sqlite3_bind_text(stmt, 2, t.url.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 3, t.title.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 4, 0);
            sqlite3_bind_int(stmt, 5, t.is_mini ? 1 : 0);
            sqlite3_step(stmt);
        }
        sqlite3_finalize(stmt);
    }
}

std::vector<SavedTab> load_saved_session(AppDatabase& db) {
    std::vector<SavedTab> list;
    if (!db.handle) return list;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "SELECT idx, url, title, incognito, is_mini FROM session_tabs ORDER BY idx ASC;",
            -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            list.push_back({
                sqlite3_column_int(stmt, 0),
                db_col_text(stmt, 1),
                db_col_text(stmt, 2),
                sqlite3_column_int(stmt, 3) != 0,
                sqlite3_column_int(stmt, 4) != 0
            });
        }
        sqlite3_finalize(stmt);
    }
    return list;
}

void clear_saved_session(AppDatabase& db) {
    db_exec(db, "DELETE FROM session_tabs;");
}
