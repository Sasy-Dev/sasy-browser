#include <glib.h>
#include <cassert>
#include <cstdio>
#include <iostream>
#include "config.hpp"
#include "db.hpp"
#include "passwords.hpp"
#include "utils.hpp"

void test_db_and_passwords() {
    AppDatabase db;
    std::string test_db = std::string(g_get_tmp_dir()) + "/mb_test.db";
    std::remove(test_db.c_str());
    std::remove((test_db + "-wal").c_str());
    std::remove((test_db + "-shm").c_str());

    int rc = sqlite3_open(test_db.c_str(), &db.handle);
    assert(rc == SQLITE_OK && db.handle != nullptr);
    db_exec(db, "PRAGMA journal_mode=WAL;");
    init_password_store(db);

    std::string master = "supersecret_pin_key";
    bool ok = save_login(db, master, "https://github.com", "testuser", "p@ssword123");
    assert(ok && "save_login should succeed");

    std::string u, p;
    bool found = get_login(db, master, "https://github.com", u, p);
    assert(found && "get_login should find stored record");
    assert(u == "testuser" && "username must match");
    assert(p == "p@ssword123" && "decrypted password must match original");

    // Wrong key must fail AES-256-GCM authentication
    std::string wu, wp;
    bool bad_found = get_login(db, "wrong_key", "https://github.com", wu, wp);
    assert(!bad_found && "AES-256-GCM must reject wrong key");

    assert(get_origin_from_url("https://www.google.com/search?q=test") == "https://www.google.com");
    assert(get_origin_from_url("http://localhost:8080/dashboard") == "http://localhost:8080");

    db_close(db);
    std::remove(test_db.c_str());
    std::remove((test_db + "-wal").c_str());
    std::remove((test_db + "-shm").c_str());
    std::cout << "[PASS] Database & AES-256-GCM Password Manager tests\n";
}

void test_url_normalization() {
    BrowserConfig cfg;
    cfg.home_url = "sasy://home";
    cfg.search_engine = "duckduckgo";

    assert(normalize_url("example.com", cfg) == "https://example.com");
    assert(normalize_url("localhost:8080", cfg) == "http://localhost:8080");
    assert(normalize_url("sasy://settings", cfg) == "sasy://settings");
    assert(normalize_url("hello world", cfg).find("duckduckgo.com/?q=hello") != std::string::npos);

    std::cout << "[PASS] URL normalization tests\n";
}

int main() {
    std::cout << "Running Sasy-Browser Test Suite...\n";
    test_url_normalization();
    test_db_and_passwords();
    std::cout << "All core tests passed successfully!\n";
    return 0;
}
