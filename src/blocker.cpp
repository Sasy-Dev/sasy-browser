#include "blocker.hpp"
#include "config.hpp"
#include "utils.hpp"

#include <libsoup/soup.h>
#include <cstdio>
#include <cstring>
#include <sstream>

static const char* kAdblockRulesJson = R"JSON([
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?doubleclick\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googlesyndication\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googleadservices\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?google-analytics\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googletagmanager\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googletagservices\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?adservice\\.google\\."},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?connect\\.facebook\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?analytics\\.tiktok\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?taboola\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?outbrain\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?criteo\\.(com|net)/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?hotjar\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?scorecardresearch\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?amazon-adsystem\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?adnxs\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?pubmatic\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?rubiconproject\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?openx\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?popads\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?sentry\\.io/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?mixpanel\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?segment\\.io/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?amplitude\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?bat\\.bing\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?(ads|arc|browser\\.events\\.data)\\.msn\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?ads\\.microsoft\\.com/"},"action":{"type":"block"}}
])JSON";

static const char* kLiteRulesJson = R"JSON([
  {"trigger":{"url-filter":"^https?://","resource-type":["script","font","media"]},"action":{"type":"block"}}
])JSON";

static std::string easylist_json_path() { return get_config_dir() + "/filters/easylist_custom.json"; }

static std::string regex_escape_literal(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '.' || c == '+' || c == '?' || c == '(' || c == ')' || c == '[' || c == ']') {
            out += "\\\\";
            out.push_back(c);
        } else if (c == '*') {
            out += ".*";
        } else if (c == '^') {
            out += "([/:?]|$)";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string convert_easylist_to_webkit_json(const std::string& easylist_txt, size_t max_rules, size_t* out_count) {
    std::stringstream ss(easylist_txt);
    std::string line, json = "[";
    size_t count = 0;

    while (std::getline(ss, line) && count < max_rules) {
        line = trim(line);
        if (line.empty() || line[0] == '!' || line[0] == '[' || starts_with(line, "@@")) continue;
        if (line.find("##") != std::string::npos || line.find("#@#") != std::string::npos || line.find("#?#") != std::string::npos) continue;

        bool third_party = false;
        size_t dollar = line.find('$');
        if (dollar != std::string::npos) {
            std::string opts = to_lower(line.substr(dollar + 1));
            line = trim(line.substr(0, dollar));
            if (opts.find("csp") != std::string::npos || opts.find("rewrite") != std::string::npos ||
                opts.find("popup") != std::string::npos || opts.find("badfilter") != std::string::npos) continue;
            if (opts.find("third-party") != std::string::npos && opts.find("~third-party") == std::string::npos) third_party = true;
        }
        if (line.size() < 4) continue;

        std::string filter_regex;
        if (starts_with(line, "||")) {
            std::string rest = line.substr(2);
            if (!rest.empty() && rest.back() == '^') rest.pop_back();
            if (rest.empty() || rest.find('/') == 0) continue;
            filter_regex = "^https?://([^/]+\\\\.)?" + regex_escape_literal(rest);
            if (rest.find('/') == std::string::npos) filter_regex += "([/:?]|$)";
        } else if (starts_with(line, "|http://") || starts_with(line, "|https://")) {
            filter_regex = "^" + regex_escape_literal(line.substr(1));
        } else {
            continue;
        }

        if (count > 0) json += ",";
        json += "{\"trigger\":{\"url-filter\":\"" + json_escape(filter_regex) + "\"";
        if (third_party) json += ",\"load-type\":[\"third-party\"]";
        json += "},\"action\":{\"type\":\"block\"}}";
        count++;
    }
    json += "]";
    if (out_count) *out_count = count;
    return json;
}

static void on_adblock_saved(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* filters = static_cast<ContentFilters*>(user_data);
    GError* err = nullptr;
    WebKitUserContentFilter* filter =
        webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    if (err) { g_error_free(err); return; }
    if (filters->adblock) webkit_user_content_filter_unref(filters->adblock);
    filters->adblock = filter;
    if (filters->on_ready) filters->on_ready();
}

static void on_easylist_saved(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* filters = static_cast<ContentFilters*>(user_data);
    GError* err = nullptr;
    WebKitUserContentFilter* filter =
        webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    if (err) { g_error_free(err); return; }
    if (filters->easylist) webkit_user_content_filter_unref(filters->easylist);
    filters->easylist = filter;
    if (filters->on_ready) filters->on_ready();
}

static void on_lite_saved(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* filters = static_cast<ContentFilters*>(user_data);
    GError* err = nullptr;
    WebKitUserContentFilter* filter =
        webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    if (err) { g_error_free(err); return; }
    if (filters->lite) webkit_user_content_filter_unref(filters->lite);
    filters->lite = filter;
    if (filters->on_ready) filters->on_ready();
}

void init_content_filters(ContentFilters& filters, std::function<void()> on_ready) {
    filters.on_ready = std::move(on_ready);
    std::string store_dir = get_config_dir() + "/filters";
    g_mkdir_with_parents(store_dir.c_str(), 0700);
    filters.store = webkit_user_content_filter_store_new(store_dir.c_str());

    GBytes* ad_bytes = g_bytes_new_static(kAdblockRulesJson, std::strlen(kAdblockRulesJson));
    webkit_user_content_filter_store_save(filters.store, "sasy-adblock-v2", ad_bytes, nullptr, on_adblock_saved, &filters);
    g_bytes_unref(ad_bytes);

    GBytes* lite_bytes = g_bytes_new_static(kLiteRulesJson, std::strlen(kLiteRulesJson));
    webkit_user_content_filter_store_save(filters.store, "sasy-mini-v4", lite_bytes, nullptr, on_lite_saved, &filters);
    g_bytes_unref(lite_bytes);

    gchar* custom_json = nullptr; gsize len = 0;
    if (g_file_get_contents(easylist_json_path().c_str(), &custom_json, &len, nullptr) && len > 2) {
        GBytes* eb = g_bytes_new_take(custom_json, len);
        webkit_user_content_filter_store_save(filters.store, "sasy-easylist-v1", eb, nullptr, on_easylist_saved, &filters);
        g_bytes_unref(eb);
    } else if (custom_json) g_free(custom_json);
}

void free_content_filters(ContentFilters& filters) {
    if (filters.adblock) { webkit_user_content_filter_unref(filters.adblock); filters.adblock = nullptr; }
    if (filters.easylist) { webkit_user_content_filter_unref(filters.easylist); filters.easylist = nullptr; }
    if (filters.lite) { webkit_user_content_filter_unref(filters.lite); filters.lite = nullptr; }
    if (filters.store) { g_object_unref(filters.store); filters.store = nullptr; }
}

void apply_content_filters(const ContentFilters& filters, WebKitUserContentManager* ucm, bool enable_adblock, bool enable_lite) {
    if (!ucm) return;
    webkit_user_content_manager_remove_all_filters(ucm);
    if (enable_adblock && filters.adblock) webkit_user_content_manager_add_filter(ucm, filters.adblock);
    if (enable_adblock && filters.easylist) webkit_user_content_manager_add_filter(ucm, filters.easylist);
    if (enable_lite && filters.lite) webkit_user_content_manager_add_filter(ucm, filters.lite);
}

struct EasyListFetchCtx {
    ContentFilters* filters;
    SoupMessage* msg;
    std::function<void(bool, const std::string&)> cb;
};

static void on_easylist_dl(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<EasyListFetchCtx*>(user_data);
    GError* err = nullptr;
    GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
    bool ok = false;
    std::string msg_out;
    if (err) {
        msg_out = err->message ? err->message : "Download failed";
        g_error_free(err);
    } else if (bytes) {
        gsize sz = 0;
        const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &sz));
        if (data && sz > 0 && (!ctx->msg || soup_message_get_status(ctx->msg) < 400)) {
            size_t count = 0;
            std::string json = convert_easylist_to_webkit_json(std::string(data, sz), 4000, &count);
            if (count > 0 && g_file_set_contents(easylist_json_path().c_str(), json.c_str(), static_cast<gssize>(json.size()), nullptr)) {
                ctx->filters->easylist_rule_count = count;
                if (ctx->filters->store) {
                    GBytes* eb = g_bytes_new(json.data(), json.size());
                    webkit_user_content_filter_store_save(ctx->filters->store, "sasy-easylist-v1", eb, nullptr, on_easylist_saved, ctx->filters);
                    g_bytes_unref(eb);
                }
                ok = true;
                msg_out = "Imported " + std::to_string(count) + " EasyList rules!";
            } else msg_out = "No valid network block rules found.";
        } else msg_out = "HTTP error downloading filter list.";
        g_bytes_unref(bytes);
    }
    if (ctx->msg) g_object_unref(ctx->msg);
    if (ctx->cb) ctx->cb(ok, msg_out);
    delete ctx;
}

void import_easylist_from_url_async(ContentFilters& filters, const std::string& raw_url,
                                    std::function<void(bool ok, const std::string& msg)> cb) {
    std::string url = trim(raw_url);
    if (!starts_with(url, "http://") && !starts_with(url, "https://")) {
        if (cb) cb(false, "Invalid http(s) URL."); return;
    }
    static SoupSession* s = nullptr;
    if (!s) { s = soup_session_new(); soup_session_set_timeout(s, 20); }
    SoupMessage* msg = soup_message_new("GET", url.c_str());
    if (!msg) { if (cb) cb(false, "Invalid URL."); return; }
    auto* ctx = new EasyListFetchCtx{&filters, msg, std::move(cb)};
    soup_session_send_and_read_async(s, msg, G_PRIORITY_DEFAULT, nullptr, on_easylist_dl, ctx);
}

void clear_custom_easylist(ContentFilters& filters) {
    std::remove(easylist_json_path().c_str());
    if (filters.easylist) { webkit_user_content_filter_unref(filters.easylist); filters.easylist = nullptr; }
    filters.easylist_rule_count = 0;
    if (filters.on_ready) filters.on_ready();
}

bool is_domain_whitelisted(AppDatabase& db, const std::string& raw_domain) {
    if (!db.handle || raw_domain.empty()) return false;
    std::string domain = to_lower(trim(raw_domain));
    sqlite3_stmt* stmt = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(db.handle, "SELECT 1 FROM adblock_whitelist WHERE domain=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, domain.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) found = true;
        sqlite3_finalize(stmt);
    }
    return found;
}

void set_domain_whitelisted(AppDatabase& db, const std::string& raw_domain, bool whitelisted) {
    if (!db.handle || raw_domain.empty()) return;
    std::string domain = to_lower(trim(raw_domain));
    sqlite3_stmt* stmt = nullptr;
    if (whitelisted) {
        if (sqlite3_prepare_v2(db.handle, "INSERT OR IGNORE INTO adblock_whitelist(domain) VALUES(?);", -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, domain.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    } else {
        if (sqlite3_prepare_v2(db.handle, "DELETE FROM adblock_whitelist WHERE domain=?;", -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, domain.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }
}

std::vector<std::string> get_adblock_whitelist(AppDatabase& db) {
    std::vector<std::string> list;
    if (!db.handle) return list;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "SELECT domain FROM adblock_whitelist ORDER BY domain ASC;", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            list.push_back(db_col_text(stmt, 0));
        }
        sqlite3_finalize(stmt);
    }
    return list;
}
