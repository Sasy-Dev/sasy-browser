#include <glib.h>
#include "site_prefs.hpp"
#include "config.hpp"
#include "utils.hpp"
#include <algorithm>

void init_site_prefs(AppDatabase& db) {
    db_exec(db,
        "CREATE TABLE IF NOT EXISTS site_zoom ("
        "domain TEXT PRIMARY KEY, zoom_pct INTEGER NOT NULL DEFAULT 100);"
        "CREATE TABLE IF NOT EXISTS site_permissions ("
        "origin TEXT NOT NULL, perm_type TEXT NOT NULL, allow INTEGER NOT NULL DEFAULT 0, "
        "PRIMARY KEY (origin, perm_type));"
        "CREATE TABLE IF NOT EXISTS scroll_positions ("
        "url TEXT PRIMARY KEY, scroll_y REAL NOT NULL DEFAULT 0, updated_at INTEGER NOT NULL DEFAULT 0); CREATE TABLE IF NOT EXISTS domain_engine (domain TEXT PRIMARY KEY, is_mini INTEGER NOT NULL DEFAULT 0);");
}

int get_site_zoom(AppDatabase& db, const std::string& url, int fallback_pct) {
    if (!db.handle) return fallback_pct;
    std::string domain = extract_domain(url);
    if (domain.empty()) return fallback_pct;
    int result = fallback_pct;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "SELECT zoom_pct FROM site_zoom WHERE domain=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, domain.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) result = std::clamp(sqlite3_column_int(stmt, 0), 60, 220);
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
    return result;
}

void set_site_zoom(AppDatabase& db, const std::string& url, int zoom_pct) {
    if (!db.handle) return;
    std::string domain = extract_domain(url);
    if (domain.empty()) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "INSERT INTO site_zoom(domain,zoom_pct) VALUES(?,?) "
            "ON CONFLICT(domain) DO UPDATE SET zoom_pct=excluded.zoom_pct;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, domain.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, std::clamp(zoom_pct, 60, 220));
        sqlite3_step(stmt);
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
}

int get_site_permission(AppDatabase& db, const std::string& origin, const std::string& perm_type) {
    if (!db.handle || origin.empty() || perm_type.empty()) return -1;
    int res = -1;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "SELECT allow FROM site_permissions WHERE origin=? AND perm_type=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, origin.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, perm_type.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) res = sqlite3_column_int(stmt, 0) ? 1 : 0;
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
    return res;
}

void set_site_permission(AppDatabase& db, const std::string& origin, const std::string& perm_type, bool allow) {
    if (!db.handle || origin.empty() || perm_type.empty()) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "INSERT INTO site_permissions(origin,perm_type,allow) VALUES(?,?,?) "
            "ON CONFLICT(origin,perm_type) DO UPDATE SET allow=excluded.allow;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, origin.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, perm_type.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 3, allow ? 1 : 0);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
}

std::vector<SitePermissionRow> list_site_permissions(AppDatabase& db) {
    std::vector<SitePermissionRow> out;
    if (!db.handle) return out;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "SELECT origin,perm_type,allow FROM site_permissions ORDER BY origin ASC, perm_type ASC;",
            -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            out.push_back({db_col_text(stmt, 0), db_col_text(stmt, 1), sqlite3_column_int(stmt, 2) != 0});
        }
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
    return out;
}

void delete_site_permission(AppDatabase& db, const std::string& origin, const std::string& perm_type) {
    if (!db.handle) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "DELETE FROM site_permissions WHERE origin=? AND perm_type=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, origin.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, perm_type.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
}

void clear_site_permissions(AppDatabase& db) { db_exec(db, "DELETE FROM site_permissions;"); }

double get_scroll_y(AppDatabase& db, const std::string& url) {
    if (!db.handle || (!starts_with(url, "http://") && !starts_with(url, "https://"))) return 0.0;
    double y = 0.0;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "SELECT scroll_y FROM scroll_positions WHERE url=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) y = sqlite3_column_double(stmt, 0);
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
    return y > 0.0 ? y : 0.0;
}

void set_scroll_y(AppDatabase& db, const std::string& url, double y) {
    if (!db.handle || (!starts_with(url, "http://") && !starts_with(url, "https://")) || y < 0.0) return;
    gint64 now = g_get_real_time() / 1000000;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "INSERT INTO scroll_positions(url,scroll_y,updated_at) VALUES(?,?,?) "
            "ON CONFLICT(url) DO UPDATE SET scroll_y=excluded.scroll_y, updated_at=excluded.updated_at;",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 2, y);
        sqlite3_bind_int64(stmt, 3, now);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
}


static std::string norm_zap_dom(const std::string& raw) {
    std::string d = to_lower(trim(raw));
    if (starts_with(d, "www.")) d = d.substr(4);
    return d;
}
void add_zapped_element(AppDatabase& db, const std::string& raw_dom, const std::string& raw_sel) {
    std::string d = norm_zap_dom(raw_dom), s = trim(raw_sel);
    if (!db.handle || d.empty() || s.empty() || s.size() > 300) return;
    if (s.find_first_of("{};<\n\r") != std::string::npos) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "INSERT OR IGNORE INTO zapped_elements(domain,selector) VALUES(?,?);", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, d.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, s.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt); sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
}
void remove_zapped_element(AppDatabase& db, const std::string& raw_dom, const std::string& selector) {
    if (!db.handle) return;
    std::string d = norm_zap_dom(raw_dom);
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "DELETE FROM zapped_elements WHERE domain=? AND selector=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, d.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, selector.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt); sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
}
void clear_zapped_elements(AppDatabase& db) { db_exec(db, "DELETE FROM zapped_elements;"); }
std::vector<ZappedRule> list_zapped_elements(AppDatabase& db) {
    std::vector<ZappedRule> out;
    if (!db.handle) return out;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "SELECT domain,selector FROM zapped_elements ORDER BY domain ASC, selector ASC;", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back({db_col_text(stmt, 0), db_col_text(stmt, 1)});
        sqlite3_finalize(stmt); if (db.path.size()) { std::string _p=get_user_data_dir()+"/zapped.txt",_o; for(const auto& _z:list_zapped_elements(db)) _o+=_z.domain+"\t"+_z.selector+"\n"; g_file_set_contents(_p.c_str(),_o.c_str(),static_cast<gssize>(_o.size()),nullptr); }
    }
    return out;
}
static void sync_zapped_txt(AppDatabase& db) {
    if (!db.handle || db.path.empty()) return;
    std::string p = get_user_data_dir() + "/zapped.txt", out;
    for (const auto& z : list_zapped_elements(db)) out += z.domain + "\t" + z.selector + "\n";
    g_file_set_contents(p.c_str(), out.c_str(), static_cast<gssize>(out.size()), nullptr);
}
void clear_zapped_for_domain(AppDatabase& db, const std::string& raw_dom) {
    if (!db.handle) return;
    std::string d = norm_zap_dom(raw_dom);
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db.handle, "DELETE FROM zapped_elements WHERE domain=?;", -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, d.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(st); sqlite3_finalize(st);
    }
    sync_zapped_txt(db);
}
