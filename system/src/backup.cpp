#include "backup.hpp"

#include <glib.h>
#include <cstdio>

std::string default_backup_path() {
    const char* home = g_get_home_dir();
    return std::string(home ? home : ".") + "/sasy-browser-backup.tar.gz";
}

static bool backup_sqlite_file(sqlite3* src, sqlite3* dst) {
    if (!src || !dst) return false;
    sqlite3_backup* bk = sqlite3_backup_init(dst, "main", src, "main");
    if (!bk) return false;
    sqlite3_backup_step(bk, -1);
    int rc = sqlite3_backup_finish(bk);
    return rc == SQLITE_OK;
}

static void remove_tmp_dir(const std::string& dir) {
    std::remove((dir + "/sasybrowser.db").c_str());
    std::remove((dir + "/config.ini").c_str());
    std::remove(dir.c_str());
}

bool export_profile_backup(AppDatabase& db, const std::string& config_path,
                           const std::string& dest_tar_gz, std::string& out_err) {
    if (!db.handle) { out_err = "Database not open."; return false; }
    gchar* tmp = g_dir_make_tmp("sasy-bk-XXXXXX", nullptr);
    if (!tmp) { out_err = "Cannot create temporary directory."; return false; }
    std::string tmp_dir = tmp; g_free(tmp);

    std::string tmp_db_path = tmp_dir + "/sasybrowser.db";
    sqlite3* dst = nullptr;
    if (sqlite3_open(tmp_db_path.c_str(), &dst) != SQLITE_OK) {
        if (dst) sqlite3_close(dst);
        remove_tmp_dir(tmp_dir);
        out_err = "Cannot create backup DB.";
        return false;
    }
    bool bk_ok = backup_sqlite_file(db.handle, dst);
    sqlite3_close(dst);
    if (!bk_ok) { remove_tmp_dir(tmp_dir); out_err = "SQLite backup failed."; return false; }

    bool has_cfg = false;
    if (!config_path.empty() && g_file_test(config_path.c_str(), G_FILE_TEST_EXISTS)) {
        gchar* data = nullptr; gsize len = 0;
        if (g_file_get_contents(config_path.c_str(), &data, &len, nullptr)) {
            has_cfg = g_file_set_contents((tmp_dir + "/config.ini").c_str(), data, static_cast<gssize>(len), nullptr) != FALSE;
            g_free(data);
        }
    }

    int exit_status = 0;
    GError* err = nullptr;
    char* argv_both[] = {
        const_cast<char*>("tar"), const_cast<char*>("-czf"), const_cast<char*>(dest_tar_gz.c_str()),
        const_cast<char*>("-C"), const_cast<char*>(tmp_dir.c_str()),
        const_cast<char*>("sasybrowser.db"), const_cast<char*>("config.ini"), nullptr
    };
    char* argv_db[] = {
        const_cast<char*>("tar"), const_cast<char*>("-czf"), const_cast<char*>(dest_tar_gz.c_str()),
        const_cast<char*>("-C"), const_cast<char*>(tmp_dir.c_str()),
        const_cast<char*>("sasybrowser.db"), nullptr
    };
    gboolean ok = g_spawn_sync(nullptr, has_cfg ? argv_both : argv_db, nullptr, G_SPAWN_SEARCH_PATH,
                               nullptr, nullptr, nullptr, nullptr, &exit_status, &err);
    remove_tmp_dir(tmp_dir);
    if (!ok || exit_status != 0) {
        out_err = err && err->message ? err->message : "tar command failed.";
        if (err) g_error_free(err);
        return false;
    }
    return true;
}

bool import_profile_backup(AppDatabase& db, const std::string& config_dir,
                           const std::string& src_tar_gz, std::string& out_err) {
    if (!db.handle) { out_err = "Database not open."; return false; }
    if (!g_file_test(src_tar_gz.c_str(), G_FILE_TEST_EXISTS)) { out_err = "Backup file not found."; return false; }

    gchar* tmp = g_dir_make_tmp("sasy-rs-XXXXXX", nullptr);
    if (!tmp) { out_err = "Cannot create temporary directory."; return false; }
    std::string tmp_dir = tmp; g_free(tmp);

    int exit_status = 0;
    GError* err = nullptr;
    char* argv[] = {
        const_cast<char*>("tar"), const_cast<char*>("-xzf"), const_cast<char*>(src_tar_gz.c_str()),
        const_cast<char*>("-C"), const_cast<char*>(tmp_dir.c_str()), nullptr
    };
    gboolean ok = g_spawn_sync(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH,
                               nullptr, nullptr, nullptr, nullptr, &exit_status, &err);
    if (!ok || exit_status != 0) {
        out_err = err && err->message ? err->message : "Failed to extract backup archive.";
        if (err) g_error_free(err);
        remove_tmp_dir(tmp_dir);
        return false;
    }

    std::string src_db_path = tmp_dir + "/sasybrowser.db";
    if (!g_file_test(src_db_path.c_str(), G_FILE_TEST_EXISTS)) {
        remove_tmp_dir(tmp_dir);
        out_err = "Invalid backup: missing sasybrowser.db.";
        return false;
    }

    sqlite3* src = nullptr;
    if (sqlite3_open_v2(src_db_path.c_str(), &src, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (src) sqlite3_close(src);
        remove_tmp_dir(tmp_dir);
        out_err = "Cannot open extracted DB.";
        return false;
    }
    bool rs_ok = backup_sqlite_file(src, db.handle);
    sqlite3_close(src);
    if (!rs_ok) { remove_tmp_dir(tmp_dir); out_err = "SQLite restore failed."; return false; }

    std::string src_cfg = tmp_dir + "/config.ini";
    if (g_file_test(src_cfg.c_str(), G_FILE_TEST_EXISTS)) {
        gchar* data = nullptr; gsize len = 0;
        if (g_file_get_contents(src_cfg.c_str(), &data, &len, nullptr)) {
            g_file_set_contents((config_dir + "/config.ini").c_str(), data, static_cast<gssize>(len), nullptr);
            g_free(data);
        }
    }
    remove_tmp_dir(tmp_dir);
    return true;
}
