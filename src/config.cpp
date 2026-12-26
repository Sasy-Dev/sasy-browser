#include "config.hpp"
#include "utils.hpp"

#include <glib.h>
#include <algorithm>
#include <sstream>
#include <vector>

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

static int get_key_int(GKeyFile* kf, const char* group, const char* key, int fallback) {
    GError* err = nullptr;
    gint val = g_key_file_get_integer(kf, group, key, &err);
    if (err) { g_error_free(err); return fallback; }
    return static_cast<int>(val);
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
        c.search_engine = get_key_string(kf, "General", "search_engine", c.search_engine);
        c.custom_search = get_key_string(kf, "General", "custom_search", c.custom_search);
        c.searxng_url = get_key_string(kf, "General", "searxng_url", c.searxng_url);
        c.ai_endpoint = get_key_string(kf, "General", "ai_endpoint", c.ai_endpoint);
        c.ai_model = get_key_string(kf, "General", "ai_model", c.ai_model);
        std::string saved_theme = get_key_string(kf, "General", "theme", c.theme);
        c.theme = (saved_theme == "light" || saved_theme == "white") ? "white" : "black";
        c.js_enabled = get_key_bool(kf, "General", "js_enabled", c.js_enabled);
        c.viewport_culling = get_key_bool(kf, "General", "viewport_culling", c.viewport_culling);
        c.overscan_px = std::clamp(get_key_int(kf, "General", "overscan_px", c.overscan_px), 200, 3000);
        c.tab_sleeping = get_key_bool(kf, "General", "tab_sleeping", c.tab_sleeping);
        c.adblock_enabled = get_key_bool(kf, "General", "adblock_enabled", c.adblock_enabled);
        c.lite_mode = get_key_bool(kf, "General", "lite_mode", c.lite_mode);
        c.auto_engine = get_key_bool(kf, "General", "auto_engine", c.auto_engine);
        c.mini_images = get_key_bool(kf, "General", "mini_images", c.mini_images);
        c.low_ram_jit = get_key_bool(kf, "General", "low_ram_jit", c.low_ram_jit);
        c.youtube_mobile = get_key_bool(kf, "General", "youtube_mobile", c.youtube_mobile);
        c.auto_mpv_youtube = get_key_bool(kf, "General", "auto_mpv_youtube", c.auto_mpv_youtube);
        c.mini_domains = get_key_string(kf, "General", "mini_domains", c.mini_domains);
        c.web_domains = get_key_string(kf, "General", "web_domains", c.web_domains);

        c.account_name = get_key_string(kf, "Account", "name", c.account_name);
        c.account_email = get_key_string(kf, "Account", "email", c.account_email);
        c.account_bio = get_key_string(kf, "Account", "bio", c.account_bio);
        c.avatar_color = safe_color(get_key_string(kf, "Account", "avatar_color", c.avatar_color));
        c.pin_salt = get_key_string(kf, "Account", "pin_salt", c.pin_salt);
        c.pin_hash = get_key_string(kf, "Account", "pin_hash", c.pin_hash);
        c.signed_in = get_key_bool(kf, "Account", "signed_in", c.signed_in);
    }
    g_key_file_free(kf);
}

void save_config(const BrowserConfig& c, const std::string& path) {
    GKeyFile* kf = g_key_file_new();
    g_key_file_set_string(kf, "General", "home_url", c.home_url.c_str());
    g_key_file_set_string(kf, "General", "search_engine", c.search_engine.c_str());
    g_key_file_set_string(kf, "General", "custom_search", c.custom_search.c_str());
    g_key_file_set_string(kf, "General", "searxng_url", c.searxng_url.c_str());
    g_key_file_set_string(kf, "General", "ai_endpoint", c.ai_endpoint.c_str());
    g_key_file_set_string(kf, "General", "ai_model", c.ai_model.c_str());
    g_key_file_set_string(kf, "General", "theme", is_light_theme(c) ? "white" : "black");
    g_key_file_set_boolean(kf, "General", "js_enabled", c.js_enabled ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "viewport_culling", c.viewport_culling ? TRUE : FALSE);
    g_key_file_set_integer(kf, "General", "overscan_px", c.overscan_px);
    g_key_file_set_boolean(kf, "General", "tab_sleeping", c.tab_sleeping ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "adblock_enabled", c.adblock_enabled ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "lite_mode", c.lite_mode ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "auto_engine", c.auto_engine ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "mini_images", c.mini_images ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "low_ram_jit", c.low_ram_jit ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "youtube_mobile", c.youtube_mobile ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "General", "auto_mpv_youtube", c.auto_mpv_youtube ? TRUE : FALSE);
    g_key_file_set_string(kf, "General", "mini_domains", c.mini_domains.c_str());
    g_key_file_set_string(kf, "General", "web_domains", c.web_domains.c_str());

    g_key_file_set_string(kf, "Account", "name", c.account_name.c_str());
    g_key_file_set_string(kf, "Account", "email", c.account_email.c_str());
    g_key_file_set_string(kf, "Account", "bio", c.account_bio.c_str());
    g_key_file_set_string(kf, "Account", "avatar_color", c.avatar_color.c_str());
    g_key_file_set_string(kf, "Account", "pin_salt", c.pin_salt.c_str());
    g_key_file_set_string(kf, "Account", "pin_hash", c.pin_hash.c_str());
    g_key_file_set_boolean(kf, "Account", "signed_in", c.signed_in ? TRUE : FALSE);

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
    return "MySearch (Independent)";
}

std::string build_search_url(const BrowserConfig& c, const std::string& query) {
    std::string q = url_encode(query);
    std::string tpl = "sasy://search?q=%s";
    if (c.search_engine == "duckduckgo") tpl = "https://duckduckgo.com/?q=%s";
    else if (c.search_engine == "google") tpl = "https://www.google.com/search?q=%s";
    else if (c.search_engine == "brave") tpl = "https://search.brave.com/search?q=%s";
    else if (c.search_engine == "startpage") tpl = "https://www.startpage.com/do/search?query=%s";
    else if (c.search_engine == "ecosia") tpl = "https://www.ecosia.org/search?q=%s";
    else if (c.search_engine == "custom") {
        std::string ct = trim(c.custom_search);
        if (starts_with(ct, "http://") || starts_with(ct, "https://") || starts_with(ct, "sasy://")) tpl = ct;
    }
    if (tpl.find("%s") != std::string::npos) { replace_all(tpl, "%s", q); return tpl; }
    return tpl + q;
}

static std::string apply_url_rewrites(std::string url, const BrowserConfig& config) {
    if (config.youtube_mobile) {
        if (starts_with(url, "https://www.youtube.com")) return "https://m.youtube.com" + url.substr(23);
        if (starts_with(url, "http://www.youtube.com")) return "https://m.youtube.com" + url.substr(22);
        if (starts_with(url, "https://youtube.com")) return "https://m.youtube.com" + url.substr(19);
    }
    return url;
}

std::string normalize_url(const std::string& raw, const BrowserConfig& config) {
    std::string s = trim(raw);
    if (s.empty()) return config.home_url;
    if (starts_with(s, "sasy://") || starts_with(s, "http://") ||
        starts_with(s, "https://") || starts_with(s, "file://") || starts_with(s, "about:")) {
        return apply_url_rewrites(s, config);
    }
    bool has_space = (s.find(' ') != std::string::npos);
    bool is_local = starts_with(s, "localhost") || starts_with(s, "127.0.0.1");
    bool has_dot = (s.find('.') != std::string::npos);
    if (!has_space && is_local) return "http://" + s;
    if (!has_space && has_dot) return apply_url_rewrites("https://" + s, config);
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

static std::vector<std::string> split_csv(const std::string& csv) {
    std::vector<std::string> out; std::stringstream ss(csv); std::string item;
    while (std::getline(ss, item, ',')) {
        item = to_lower(trim(item));
        if (starts_with(item, "www.")) item = item.substr(4);
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

static std::string join_csv(const std::vector<std::string>& items) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) { if (i > 0) out += ','; out += items[i]; }
    return out;
}

static bool domain_matches_list(const std::string& domain, const std::string& csv) {
    if (domain.empty()) return false;
    for (const auto& rule : split_csv(csv)) {
        if (domain == rule) return true;
        if (domain.size() > rule.size() + 1 &&
            domain.compare(domain.size() - rule.size() - 1, rule.size() + 1, "." + rule) == 0) return true;
    }
    return false;
}

int get_domain_engine_rule(const BrowserConfig& c, const std::string& uri) {
    if (!c.auto_engine) return 0;
    std::string domain = extract_domain(uri);
    if (domain.empty()) return 0;
    if (domain_matches_list(domain, c.web_domains)) return 2;
    if (domain_matches_list(domain, c.mini_domains)) return 1;
    return 0;
}

void set_domain_engine_rule(BrowserConfig& c, const std::string& uri, bool use_mini) {
    std::string domain = extract_domain(uri);
    if (domain.empty()) return;
    auto mini_list = split_csv(c.mini_domains), web_list = split_csv(c.web_domains);
    mini_list.erase(std::remove(mini_list.begin(), mini_list.end(), domain), mini_list.end());
    web_list.erase(std::remove(web_list.begin(), web_list.end(), domain), web_list.end());
    if (use_mini) mini_list.push_back(domain); else web_list.push_back(domain);
    c.mini_domains = join_csv(mini_list); c.web_domains = join_csv(web_list);
}
