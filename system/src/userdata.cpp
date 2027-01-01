#include "userdata.hpp"
#include "config.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

static constexpr int MAX_HISTORY_ENTRIES = 5000;

static std::vector<std::string> split_tsv_line(const std::string& line) {
    std::vector<std::string> cols;
    std::string cur;
    for (char c : line) {
        if (c == '\t') { cols.push_back(unescape_tsv_field(cur)); cur.clear(); }
        else cur.push_back(c);
    }
    cols.push_back(unescape_tsv_field(cur));
    return cols;
}

static bool is_valid_trackable_url(const std::string& url) {
    return starts_with(url, "http://") || starts_with(url, "https://");
}

static void sync_favorites_txt(const UserData& data) {
    if (!data.db || data.db->path.empty()) return;
    std::string p = get_user_data_dir() + "/favorites.txt", out;
    for (const auto& b : data.bookmarks) out += b.url + "\t" + b.title + "\n";
    g_file_set_contents(p.c_str(), out.c_str(), static_cast<gssize>(out.size()), nullptr);
}
static void reload_caches(UserData& data) {
    data.bookmarks.clear();
    sync_favorites_txt(data);
    data.history.clear();
    if (!data.db || !data.db->handle) return;

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(data.db->handle,
            "SELECT url, title, created_at FROM bookmarks ORDER BY created_at DESC;", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            data.bookmarks.push_back({db_col_text(stmt, 0), db_col_text(stmt, 1), sqlite3_column_int64(stmt, 2)});
        }
        sqlite3_finalize(stmt);
    }
    if (sqlite3_prepare_v2(data.db->handle,
            "SELECT url, title, visited_at, visits FROM history ORDER BY visited_at DESC LIMIT 2000;", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            data.history.push_back({db_col_text(stmt, 0), db_col_text(stmt, 1),
                                    sqlite3_column_int64(stmt, 2), sqlite3_column_int(stmt, 3)});
        }
        sqlite3_finalize(stmt);
    }
}

static void migrate_legacy_tsv(UserData& data) {
    std::string dir = get_config_dir();
    gchar* contents = nullptr;
    gsize len = 0;

    if (db_count_rows(*data.db, "bookmarks") == 0 &&
        g_file_get_contents((dir + "/bookmarks.tsv").c_str(), &contents, &len, nullptr)) {
        std::stringstream ss(std::string(contents, len));
        g_free(contents);
        db_exec(*data.db, "BEGIN;");
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(data.db->handle,
                "INSERT OR IGNORE INTO bookmarks(url,title,created_at) VALUES(?,?,?);", -1, &stmt, nullptr) == SQLITE_OK) {
            std::string line;
            while (std::getline(ss, line)) {
                auto cols = split_tsv_line(line);
                if (cols.size() < 2 || cols[0].empty()) continue;
                sqlite3_reset(stmt);
                sqlite3_bind_text(stmt, 1, cols[0].c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, cols[1].c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(stmt, 3, cols.size() >= 3 ? g_ascii_strtoll(cols[2].c_str(), nullptr, 10) : 0);
                sqlite3_step(stmt);
            }
            sqlite3_finalize(stmt);
        }
        db_exec(*data.db, "COMMIT;");
    }

    contents = nullptr;
    len = 0;
    if (db_count_rows(*data.db, "history") == 0 &&
        g_file_get_contents((dir + "/history.tsv").c_str(), &contents, &len, nullptr)) {
        std::stringstream ss(std::string(contents, len));
        g_free(contents);
        db_exec(*data.db, "BEGIN;");
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(data.db->handle,
                "INSERT OR IGNORE INTO history(url,title,visited_at,visits) VALUES(?,?,?,?);", -1, &stmt, nullptr) == SQLITE_OK) {
            std::string line;
            while (std::getline(ss, line)) {
                auto cols = split_tsv_line(line);
                if (cols.size() < 2 || cols[0].empty()) continue;
                sqlite3_reset(stmt);
                sqlite3_bind_text(stmt, 1, cols[0].c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, cols[1].c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(stmt, 3, cols.size() >= 3 ? g_ascii_strtoll(cols[2].c_str(), nullptr, 10) : 0);
                sqlite3_bind_int(stmt, 4, cols.size() >= 4 ? std::max(1, std::atoi(cols[3].c_str())) : 1);
                sqlite3_step(stmt);
            }
            sqlite3_finalize(stmt);
        }
        db_exec(*data.db, "COMMIT;");
    }
}

void load_user_data(UserData& data, AppDatabase& db) {
    data.db = &db;
    data.bookmarks_path = db.path;
    data.history_path = db.path;
    migrate_legacy_tsv(data);
    reload_caches(data);
    sync_favorites_txt(data);
}

void save_bookmarks(const UserData&) {
    // Persisted immediately via SQLite
}

void save_history(const UserData&) {
    // Persisted immediately via SQLite
}

bool is_bookmarked(const UserData& data, const std::string& url) {
    if (url.empty()) return false;
    for (const auto& b : data.bookmarks) {
        if (b.url == url) return true;
    }
    return false;
}

void add_or_update_bookmark(UserData& data, const std::string& raw_url, const std::string& raw_title) {
    std::string url = trim(raw_url);
    if (url.empty() || starts_with(url, "sasy://action/") || !data.db || !data.db->handle) return;
    std::string title = trim(raw_title);
    if (title.empty()) title = url;
    gint64 now = g_get_real_time() / 1000000;

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(data.db->handle,
            "INSERT INTO bookmarks(url,title,created_at) VALUES(?,?,?) "
            "ON CONFLICT(url) DO UPDATE SET title=excluded.title;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 3, now);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    reload_caches(data);
    sync_favorites_txt(data);
}

bool remove_bookmark(UserData& data, const std::string& url) {
    if (!data.db || !data.db->handle) return false;
    sqlite3_stmt* stmt = nullptr;
    int changes = 0;
    if (sqlite3_prepare_v2(data.db->handle, "DELETE FROM bookmarks WHERE url=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        changes = sqlite3_changes(data.db->handle);
        sqlite3_finalize(stmt);
    }
    reload_caches(data);
    sync_favorites_txt(data);
    return changes > 0;
}

bool toggle_bookmark(UserData& data, const std::string& raw_url, const std::string& raw_title) {
    std::string url = trim(raw_url);
    if (is_bookmarked(data, url)) {
        remove_bookmark(data, url);
        return false;
    }
    add_or_update_bookmark(data, url, raw_title);
    return true;
}

void clear_bookmarks(UserData& data) {
    if (!data.db || !data.db->handle) return;
    db_exec(*data.db, "DELETE FROM bookmarks;");
    data.bookmarks.clear();
    sync_favorites_txt(data);
}

std::vector<BookmarkEntry> search_bookmarks(const UserData& data, const std::string& raw_query) {
    std::string q = to_lower(trim(raw_query));
    if (q.empty()) return data.bookmarks;
    std::vector<BookmarkEntry> out;
    for (const auto& b : data.bookmarks) {
        if (to_lower(b.title).find(q) != std::string::npos ||
            to_lower(b.url).find(q) != std::string::npos) {
            out.push_back(b);
        }
    }
    return out;
}

void record_history(UserData& data, const std::string& raw_url, const std::string& raw_title) {
    std::string url = trim(raw_url);
    if (!is_valid_trackable_url(url) || !data.db || !data.db->handle) return;
    std::string title = trim(raw_title);
    if (title.empty()) title = url;
    gint64 now = g_get_real_time() / 1000000;

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(data.db->handle,
            "INSERT INTO history(url,title,visited_at,visits) VALUES(?,?,?,1) "
            "ON CONFLICT(url) DO UPDATE SET title=excluded.title, visited_at=excluded.visited_at, visits=history.visits+1;",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 3, now);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    if (sqlite3_prepare_v2(data.db->handle,
            "DELETE FROM history WHERE url NOT IN (SELECT url FROM history ORDER BY visited_at DESC LIMIT ?);",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, MAX_HISTORY_ENTRIES);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    reload_caches(data);
    sync_favorites_txt(data);
}

bool remove_history_entry(UserData& data, const std::string& url) {
    if (!data.db || !data.db->handle) return false;
    sqlite3_stmt* stmt = nullptr;
    int changes = 0;
    if (sqlite3_prepare_v2(data.db->handle, "DELETE FROM history WHERE url=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        changes = sqlite3_changes(data.db->handle);
        sqlite3_finalize(stmt);
    }
    reload_caches(data);
    sync_favorites_txt(data);
    return changes > 0;
}

void clear_history(UserData& data) {
    if (!data.db || !data.db->handle) return;
    db_exec(*data.db, "DELETE FROM history;");
    data.history.clear();
}

std::vector<HistoryEntry> search_history(const UserData& data, const std::string& raw_query) {
    std::string q = to_lower(trim(raw_query));
    if (q.empty()) return data.history;
    std::vector<HistoryEntry> out;
    if (data.db && data.db->handle) {
        std::string like = "%" + q + "%";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(data.db->handle,
                "SELECT url, title, visited_at, visits FROM history "
                "WHERE lower(title) LIKE ? OR lower(url) LIKE ? "
                "ORDER BY visited_at DESC LIMIT 500;", -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, like.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 2, like.c_str(), -1, SQLITE_TRANSIENT);
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                out.push_back({db_col_text(stmt, 0), db_col_text(stmt, 1),
                               sqlite3_column_int64(stmt, 2), sqlite3_column_int(stmt, 3)});
            }
            sqlite3_finalize(stmt);
        }
        return out;
    }
    for (const auto& h : data.history) {
        if (to_lower(h.title).find(q) != std::string::npos ||
            to_lower(h.url).find(q) != std::string::npos) {
            out.push_back(h);
        }
    }
    return out;
}

std::string format_timestamp(gint64 epoch_sec) {
    if (epoch_sec <= 0) return "";
    GDateTime* dt = g_date_time_new_from_unix_local(epoch_sec);
    if (!dt) return "";
    gchar* s = g_date_time_format(dt, "%Y-%m-%d %H:%M");
    std::string out = s ? s : "";
    g_free(s);
    g_date_time_unref(dt);
    return out;
}
