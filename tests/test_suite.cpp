#include <glib.h>
#include <cassert>
#include <cstdio>
#include <iostream>
#include "blocker.hpp"
#include "config.hpp"
#include "db.hpp"
#include "json.hpp"
#include "mini_css.hpp"
#include "passwords.hpp"
#include "utils.hpp"

void test_db_and_passwords() {
    AppDatabase db;
    std::string test_db = std::string(g_get_tmp_dir()) + "/sasy_test.db";
    std::remove(test_db.c_str()); std::remove((test_db + "-wal").c_str()); std::remove((test_db + "-shm").c_str());
    assert(sqlite3_open(test_db.c_str(), &db.handle) == SQLITE_OK);
    db_exec(db, "PRAGMA journal_mode=WAL;");
    init_password_store(db);

    std::string master = "supersecret_pin_key";
    assert(save_login(db, master, "https://github.com", "testuser", "p@ssword123"));
    std::string u, p, wu, wp;
    assert(get_login(db, master, "https://github.com", u, p) && u == "testuser" && p == "p@ssword123");
    assert(!get_login(db, "wrong_key", "https://github.com", wu, wp));
    db_close(db);
    std::remove(test_db.c_str()); std::remove((test_db + "-wal").c_str()); std::remove((test_db + "-shm").c_str());
    std::cout << "[PASS] Database & AES-256-GCM Password Manager tests\n";
}

void test_url_normalization() {
    BrowserConfig cfg; cfg.home_url = "sasy://home"; cfg.search_engine = "duckduckgo";
    assert(normalize_url("example.com", cfg) == "https://example.com");
    assert(normalize_url("localhost:8080", cfg) == "http://localhost:8080");
    assert(normalize_url("sasy://settings", cfg) == "sasy://settings");
    assert(normalize_url("hello world", cfg).find("duckduckgo.com/?q=hello") != std::string::npos);
    std::cout << "[PASS] URL normalization tests\n";
}

void test_css_json_easylist() {
    JsonVal root;
    assert(parse_json("{\"name\":\"TestExt\",\"version\":\"2.0\",\"content_scripts\":[{\"matches\":[\"<all_urls>\"]}]}", root));
    assert(root.get("name")->as_str() == "TestExt");

    MiniCssSheet sheet;
    parse_css_stylesheet(".hidden { display: none; } .row { display: flex; } #hero { color: #ffffff; font-weight: bold; }", sheet);
    auto s1 = compute_element_style(sheet, "div", "", "hidden", "");
    assert(s1.hidden);
    auto s2 = compute_element_style(sheet, "div", "hero", "row", "");
    assert(s2.is_flex_or_grid && s2.bold && s2.color == "#ffffff");

    size_t n = 0;
    std::string ej = convert_easylist_to_webkit_json("! comment\n||doubleclick.net^\n##.ad-box\n@@||safe.org^\n||tracker.example.com^$third-party\n", 100, &n);
    assert(n == 2 && ej.find("doubleclick") != std::string::npos && ej.find("third-party") != std::string::npos);
    std::cout << "[PASS] JSON, MiniCSS & EasyList converter tests\n";
}

int main() {
    std::cout << "Running Sasy-Browser Test Suite...\n";
    test_url_normalization();
    test_db_and_passwords();
    test_css_json_easylist();
    std::cout << "All core tests passed successfully!\n";
    return 0;
}
