#include <cstring>
#include "config.hpp"
#include "utils.hpp"

#include <glib.h>

static std::string get_key_string(GKeyFile* kf, const char* group, const char* key, const std::string& fallback) {
    gchar* val = g_key_file_get_string(kf, group, key, nullptr);
    if (!val) return fallback;
    std::string out = val;
    g_free(val);
    return out;
}

static bool get_key_bool(GKeyFile* kf, const char* group, const char* key, bool fallback) {
    GError* err = nullptr;
    gboolean val = g_key_file_get_boolean(kf, group, key, &err);
    if (err) { g_error_free(err); return fallback; }
    return val != FALSE;
}

std::string get_config_dir() {
    std::string dir = std::string(g_get_user_config_dir()) + "/sasy-browser";
    g_mkdir_with_parents(dir.c_str(), 0700);
    return dir;
}

std::string get_config_file_path() { return get_config_dir() + "/config.ini"; }
bool is_light_theme(const BrowserConfig& c) { return c.theme == "light" || c.theme == "white"; }

void load_config(BrowserConfig& c, std::string& out_path) {
    out_path = get_config_file_path();
    GKeyFile* kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, out_path.c_str(), G_KEY_FILE_NONE, nullptr)) {
        c.home_url = get_key_string(kf, "General", "home_url", c.home_url);
        if (c.home_url == "info://home" || c.home_url.empty()) c.home_url = "https://www.bing.com";
        c.search_engine = get_key_string(kf, "General", "search_engine", c.search_engine);
        c.bing_partner_id = get_key_string(kf, "General", "bing_partner_id", c.bing_partner_id);
        c.custom_search = get_key_string(kf, "General", "custom_search", c.custom_search);
        std::string saved_theme = get_key_string(kf, "General", "theme", c.theme);
        c.theme = (saved_theme == "light" || saved_theme == "white") ? "white" : "black";
        c.mini_mode = get_key_bool(kf, "General", "mini_mode", c.mini_mode);
        c.disable_js = get_key_bool(kf, "General", "disable_js", c.disable_js);
        c.adblock_enabled = get_key_bool(kf, "General", "adblock_enabled", c.adblock_enabled);
        c.restore_session = get_key_bool(kf, "General", "restore_session", c.restore_session);
        c.low_ram_jit = get_key_bool(kf, "General", "low_ram_jit", c.low_ram_jit);
        c.block_images = get_key_bool(kf, "General", "block_images", c.block_images);
        c.zero_cookies = get_key_bool(kf, "General", "zero_cookies", c.zero_cookies);
        c.check_updates = get_key_bool(kf, "General", "check_updates", c.check_updates);

        c.pin_salt = get_key_string(kf, "Account", "pin_salt", c.pin_salt);
        c.pin_hash = get_key_string(kf, "Account", "pin_hash", c.pin_hash);
    }
    g_key_file_free(kf);
}

void save_config(const BrowserConfig& c, const std::string& path) {
    GKeyFile* kf = g_key_file_new();
    g_key_file_set_string(kf, "General", "home_url", c.home_url.c_str());
    g_key_file_set_string(kf, "General", "search_engine", c.search_engine.c_str());
    g_key_file_set_string(kf, "General", "bing_partner_id", c.bing_partner_id.c_str());
    g_key_file_set_string(kf, "General", "custom_search", c.custom_search.c_str());
    g_key_file_set_string(kf, "General", "theme", is_light_theme(c) ? "white" : "black");
    g_key_file_set_boolean(kf, "General", "mini_mode", c.mini_mode ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "disable_js", c.disable_js ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "adblock_enabled", c.adblock_enabled ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "restore_session", c.restore_session ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "low_ram_jit", c.low_ram_jit ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "block_images", c.block_images ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "zero_cookies", c.zero_cookies ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "check_updates", c.check_updates ? TRUE : FALSE);

    g_key_file_set_string(kf, "Account", "pin_salt", c.pin_salt.c_str());
    g_key_file_set_string(kf, "Account", "pin_hash", c.pin_hash.c_str());

    gsize length = 0;
    gchar* data = g_key_file_to_data(kf, &length, nullptr);
    if (data) { g_file_set_contents(path.c_str(), data, static_cast<gssize>(length), nullptr); g_free(data); }
    g_key_file_free(kf);
}

std::string search_engine_label(const BrowserConfig& c) {
    if (c.search_engine == "duckduckgo") return "DuckDuckGo";
    if (c.search_engine == "google") return "Google";
    if (c.search_engine == "brave") return "Brave Search";
    if (c.search_engine == "startpage") return "Startpage";
    if (c.search_engine == "ecosia") return "Ecosia";
    if (c.search_engine == "custom") return "Custom";
    return "Bing";
}

std::string build_search_url(const BrowserConfig& c, const std::string& query) {
    std::string q = url_encode(query);
    std::string partner = c.bing_partner_id.empty() ? "SASYBR1" : c.bing_partner_id;
    bool dark = !is_light_theme(c);

    std::string tpl = "https://www.bing.com/search?q=%s&form=" + partner;
    if (c.search_engine == "duckduckgo") tpl = std::string("https://duckduckgo.com/?q=%s&kae=") + (dark ? "d" : "-1");
    else if (c.search_engine == "google") tpl = "https://www.google.com/search?q=%s";
    else if (c.search_engine == "brave") tpl = "https://search.brave.com/search?q=%s";
    else if (c.search_engine == "startpage") tpl = "https://www.startpage.com/do/search?query=%s";
    else if (c.search_engine == "ecosia") tpl = "https://www.ecosia.org/search?q=%s";
    else if (c.search_engine == "custom") {
        std::string ct = trim(c.custom_search);
        if (starts_with(ct, "http://") || starts_with(ct, "https://") || starts_with(ct, "info://")) tpl = ct;
    }
    if (tpl.find("%s") != std::string::npos) { replace_all(tpl, "%s", q); return tpl; }
    return tpl + q;
}

std::string normalize_url(const std::string& raw, const BrowserConfig& config) {
    std::string s = trim(raw);
    if (s.empty()) return config.home_url;
    if (starts_with(s, "info://") || starts_with(s, "http://") ||
        starts_with(s, "https://") || starts_with(s, "file://") || starts_with(s, "about:")) {
        return s;
    }
    bool has_space = (s.find(' ') != std::string::npos);
    bool is_local = starts_with(s, "localhost") || starts_with(s, "127.0.0.1");
    bool has_dot = (s.find('.') != std::string::npos);
    if (!has_space && is_local) return "http://" + s;
    if (!has_space && has_dot) return "https://" + s;
    return build_search_url(config, s);
}

std::string extract_domain(const std::string& uri) {
    if (!starts_with(uri, "http://") && !starts_with(uri, "https://")) return "";
    size_t start = uri.find("://") + 3;
    size_t end = uri.find_first_of("/?#", start);
    std::string host = (end == std::string::npos) ? uri.substr(start) : uri.substr(start, end - start);
    size_t at = host.rfind('@'); if (at != std::string::npos) host = host.substr(at + 1);
    size_t colon = host.find(':'); if (colon != std::string::npos) host = host.substr(0, colon);
    host = to_lower(trim(host));
    if (starts_with(host, "www.")) host = host.substr(4);
    return host;
}

std::string get_user_data_dir() {
    const char* home = g_get_home_dir();
    if (home && *home) {
        std::string huser = std::string(home) + "/sasy-browser/user";
        if (g_file_test(huser.c_str(), G_FILE_TEST_IS_DIR)) return huser;
    }
    gchar* exe = g_file_read_link("/proc/self/exe", nullptr);
    if (exe) {
        gchar* bin_dir = g_path_get_dirname(exe);
        gchar* base = g_path_get_basename(bin_dir);
        if (g_strcmp0(base, "system") == 0) {
            gchar* parent = g_path_get_dirname(bin_dir);
            std::string udir = std::string(parent) + "/user";
            g_free(parent); g_free(base); g_free(bin_dir); g_free(exe);
            g_mkdir_with_parents(udir.c_str(), 0700);
            return udir;
        }
        g_free(base); g_free(bin_dir); g_free(exe);
    }
    std::string fb = std::string(g_get_user_config_dir()) + "/sasy-browser/user";
    g_mkdir_with_parents(fb.c_str(), 0700);
    return fb;
}
