#include "browser.hpp"
#include "live_search.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <sstream>

static std::string g_inflight_search_query;

static void cache_live_results_to_index(BrowserApp* app, const std::vector<SearchEntry>& items) {
    if (items.empty()) return;
    std::set<std::string> known;
    for (const auto& e : app->search_index.entries) known.insert(e.url);
    bool changed = false;
    for (const auto& e : items) {
        if (!known.count(e.url) && (starts_with(e.url, "http://") || starts_with(e.url, "https://"))) {
            app->search_index.entries.push_back(e);
            known.insert(e.url);
            changed = true;
        }
    }
    if (changed) save_search_index(app->search_index);
}

static void start_live_search(BrowserApp* app, const std::string& query, bool append_more) {
    std::string q = trim(query);
    if (q.empty()) return;
    std::string next_params;
    if (append_more) {
        if (app->live_state.query != q || app->live_state.next_params.empty()) return;
        next_params = app->live_state.next_params;
    } else {
        if (g_inflight_search_query == q) return;
        g_inflight_search_query = q;
    }

    fetch_live_search_async(q, next_params, "", [app, q, append_more](const LiveSearchResponse& resp) {
        if (!append_more && g_inflight_search_query == q) g_inflight_search_query.clear();
        if (append_more && app->live_state.query == q) {
            std::set<std::string> seen;
            for (const auto& e : app->live_state.results) seen.insert(e.url);
            for (const auto& e : resp.results) {
                if (!seen.count(e.url)) { app->live_state.results.push_back(e); seen.insert(e.url); }
            }
            app->live_state.next_params = resp.next_params;
            if (!resp.source.empty()) app->live_state.source = resp.source;
            app->live_state.error = resp.error;
        } else {
            app->live_state.query = q; app->live_state.results = resp.results;
            app->live_state.next_params = resp.next_params; app->live_state.source = resp.source; app->live_state.error = resp.error;
        }
        cache_live_results_to_index(app, resp.results);
        if (WebKitWebView* v = get_current_webview(app)) {
            const gchar* u = webkit_web_view_get_uri(v);
            if (u && starts_with(u, "sasy://search") && trim(extract_query_param(u, "q")) == q)
                webkit_web_view_reload(v);
        }
    });
}

static void on_index_js_finished(GObject* source_object, GAsyncResult* result, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    auto* view = WEBKIT_WEB_VIEW(source_object);
    const gchar* raw_uri = webkit_web_view_get_uri(view);
    std::string uri = raw_uri ? raw_uri : "";
    if (!starts_with(uri, "http://") && !starts_with(uri, "https://")) return;

    const gchar* ft = webkit_web_view_get_title(view);
    std::string title = ft ? ft : "", snippet, keywords;
    GError* err = nullptr;
    JSCValue* value = webkit_web_view_evaluate_javascript_finish(view, result, &err);
    if (err) g_error_free(err);
    else if (value) {
        if (jsc_value_is_string(value)) {
            gchar* str = jsc_value_to_string(value);
            if (str) {
                std::stringstream ss(str);
                std::string line;
                if (std::getline(ss, line) && !trim(line).empty()) title = line;
                if (std::getline(ss, line)) snippet = line;
                if (std::getline(ss, line)) keywords = line;
                g_free(str);
            }
        }
        g_object_unref(value);
    }
    upsert_search_entry(app->search_index, uri, title, snippet, keywords, true);
}

void index_loaded_page(BrowserApp* app, WebKitWebView* view) {
    const gchar* raw_uri = webkit_web_view_get_uri(view);
    std::string uri = raw_uri ? raw_uri : "";
    if (!starts_with(uri, "http://") && !starts_with(uri, "https://")) return;
    const gchar* t = webkit_web_view_get_title(view);
    record_history(app->user_data, uri, t ? t : uri);

    static const char* kScript =
        "(function(){function c(s){return (s||'').replace(/[\\r\\n\\t]+/g,' ').replace(/\\s+/g,' ').trim();}"
        "var m=document.querySelector('meta[name=\"description\"]')||document.querySelector('meta[property=\"og:description\"]');"
        "var d=m?c(m.content):'',b=document.body?c(document.body.innerText).slice(0,260):'',k=document.querySelector('meta[name=\"keywords\"]');"
        "return c(document.title).slice(0,160)+'\\n'+(d||b).slice(0,260)+'\\n'+(k?c(k.content).slice(0,160):'');})()";
    webkit_web_view_evaluate_javascript(view, kScript, -1, nullptr, nullptr, nullptr, on_index_js_finished, app);
}

static std::string render_cookies_html(const BrowserApp* app) {
    bool light = is_light_theme(app->config);
    std::string bg = light ? "#f4f6f9" : "#0b0b0d", card = light ? "#ffffff" : "#16161a";
    std::string fg = light ? "#202124" : "#f1f3f4", muted = light ? "#5f6368" : "#9aa0a6";
    std::string acc = light ? "#1a73e8" : "#8ab4f8", bdr = light ? "#d8dde4" : "#2e2e36";
    std::string items;
    if (app->cookie_domains.empty()) items = "<p style='color:" + muted + "'>Click Refresh to scan stored cookies.</p>";
    else for (const auto& d : app->cookie_domains) {
        std::string ed = html_escape(d);
        items += "<div style='display:flex;justify-content:space-between;align-items:center;padding:10px 0;border-bottom:1px solid " + bdr + "'>"
                 "<span>" + ed + "</span><button data-d='" + ed + "' onclick=\"send('cookie_delete_domain',{domain:this.dataset.d})\">Delete</button></div>";
    }
    return "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Cookies</title><style>"
           "body{margin:0;background:" + bg + ";color:" + fg + ";font-family:sans-serif}.w{max-width:760px;margin:28px auto;padding:0 20px}"
           ".c{background:" + card + ";border:1px solid " + bdr + ";border-radius:18px;padding:22px}"
           "button{padding:7px 14px;border:none;border-radius:999px;background:" + acc + ";color:" + bg + ";font-weight:600;cursor:pointer;margin-right:6px}"
           "a{color:" + acc + ";text-decoration:none;margin-right:12px}</style></head><body><div class='w'>"
           "<p><a href='https://www.bing.com'>Home</a><a href='sasy://adblock'>Adblock</a></p>"
           "<div class='c'><h2 style='margin-top:0'>Cookies by Domain (" + std::to_string(app->cookie_domains.size()) + ")</h2>"
           "<p><button onclick=\"send('cookies_refresh')\">Refresh</button><button onclick=\"send('clear_cookies')\">Clear All</button></p>" + items + "</div></div>"
           "<script>function send(a,p){var s=['action='+encodeURIComponent(a)];if(p)Object.keys(p).forEach(function(k){"
           "s.push(encodeURIComponent(k)+'='+encodeURIComponent(p[k]));});window.webkit.messageHandlers.sasy.postMessage(s.join('&'));}</script></body></html>";
}

static void reload_if_on_cookies(BrowserApp* app) {
    if (WebKitWebView* v = get_current_webview(app)) {
        const gchar* u = webkit_web_view_get_uri(v);
        if (u && starts_with(u, "sasy://cookies")) webkit_web_view_reload(v);
    }
}

void on_mybrowser_scheme(WebKitURISchemeRequest* request, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    const gchar* raw_uri = webkit_uri_scheme_request_get_uri(request);
    std::string uri = raw_uri ? raw_uri : "";
    std::string route = parse_internal_route(uri);

    if (route == "search") {
        std::string q = trim(extract_query_param(uri, "q"));
        if (!q.empty() && app->live_state.query != q) start_live_search(app, q, false);
    }
    std::string html;
    if (route == "cookies") html = render_cookies_html(app);
    else if (route == "extensions") html = render_extensions_html(app);
    else if (route == "permissions") html = render_permissions_html(app);
    else if (route == "backup") html = render_backup_html(app);
    else html = render_internal_page(app->config, app->search_index, app->user_data, app->downloads, app->live_state, app->config_path, uri, app->filters.easylist_rule_count);

    GInputStream* stream = g_memory_input_stream_new_from_data(g_strdup(html.c_str()), static_cast<gssize>(html.size()), g_free);
    webkit_uri_scheme_request_finish(request, stream, static_cast<gssize>(html.size()), "text/html; charset=utf-8");
    g_object_unref(stream);
}

void on_ext_script_message(WebKitUserContentManager*, WebKitJavascriptResult* js_result, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !slot->web_view) return;
    const gchar* cur = webkit_web_view_get_uri(slot->web_view);
    if (!cur || (!starts_with(cur, "http://") && !starts_with(cur, "https://"))) return;
    JSCValue* value = webkit_javascript_result_get_js_value(js_result);
    if (!value || !jsc_value_is_string(value)) return;
    gchar* raw = jsc_value_to_string(value);
    if (!raw) return;
    auto p = parse_kv_payload(raw); g_free(raw);
    std::string a = p["a"];
    if (a == "open" && (starts_with(p["u"], "http://") || starts_with(p["u"], "https://")))
        create_tab(slot->app, p["u"], nullptr, slot->incognito);
    else if (!slot->incognito && a == "set") ext_storage_set(slot->app->db, p["e"], p["k"], p["v"]);
    else if (!slot->incognito && a == "rm") ext_storage_remove(slot->app->db, p["e"], p["k"]);
}

void on_script_message(WebKitUserContentManager*, WebKitJavascriptResult* js_result, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !slot->web_view) return;
    BrowserApp* app = slot->app; WebKitWebView* view = slot->web_view;
    const gchar* cur = webkit_web_view_get_uri(view);
    if (!cur) return;

    JSCValue* value = webkit_javascript_result_get_js_value(js_result);
    if (!value || !jsc_value_is_string(value)) return;
    gchar* raw = jsc_value_to_string(value);
    if (!raw) return;
    auto p = parse_kv_payload(raw); g_free(raw);
    std::string act = p["action"];

    // Allowed from external forms too: prompt to save login (never in incognito)
    if (act == "prompt_save_login" && !slot->incognito) {
        std::string o = p["origin"], u = p["u"], pass = p["p"];
        std::string eu, ep;
        std::string m = app->config.pin_hash.empty() ? "default_master_key" : app->config.pin_hash;
        if (!get_login(app->db, m, o, eu, ep) || eu != u || ep != pass) show_save_login_prompt(app, o, u, pass);
        return;
    }

    if (!starts_with(cur, "sasy://")) return;

    if (act == "navigate") { navigate_current(app, p["url"]); return; }
    if (act == "search_local") { std::string q = trim(p["q"]); app->live_state = LiveSearchViewState{}; navigate_current(app, q.empty() ? "sasy://search" : "sasy://search?q=" + url_encode(q)); return; }
    if (act == "search_bookmarks") { std::string q = trim(p["q"]); navigate_current(app, q.empty() ? "sasy://bookmarks" : "sasy://bookmarks?q=" + url_encode(q)); return; }
    if (act == "search_history") { std::string q = trim(p["q"]); navigate_current(app, q.empty() ? "sasy://history" : "sasy://history?q=" + url_encode(q)); return; }
    if (act == "search_more") { std::string q = trim(extract_query_param(cur, "q")); if (!q.empty()) start_live_search(app, q, true); return; }
    if (act == "open_ext") { open_externally(p["url"], true); return; }
    if (act == "bookmark_add") { add_or_update_bookmark(app->user_data, p["url"], p["title"]); update_star_button(app); webkit_web_view_reload(view); return; }
    if (act == "bookmark_remove") { remove_bookmark(app->user_data, p["url"]); update_star_button(app); webkit_web_view_reload(view); return; }
    if (act == "bookmarks_clear") { clear_bookmarks(app->user_data); update_star_button(app); webkit_web_view_reload(view); return; }
    if (act == "history_remove") { remove_history_entry(app->user_data, p["url"]); webkit_web_view_reload(view); return; }
    if (act == "history_clear") { clear_history(app->user_data); webkit_web_view_reload(view); return; }
    if (act == "dl_start") { start_download(app->downloads, p["url"]); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_pause") { pause_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_resume") { resume_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_cancel") { cancel_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_remove") { remove_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_delete_file") { delete_download_file(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_clear") { clear_finished_downloads(app->downloads); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_open") { open_externally(p["path"], false); return; }
    if (act == "dl_open_folder") { open_externally(app->downloads.download_dir, false); return; }
    if (act == "adblock_toggle") { app->config.adblock_enabled = !app->config.adblock_enabled; save_config(app->config, app->config_path); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "adblock_wl_add") { set_domain_whitelisted(app->db, p["domain"], true); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "adblock_wl_remove") { set_domain_whitelisted(app->db, p["domain"], false); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "cookies_refresh") { refresh_cookie_domains(app, [app]() { reload_if_on_cookies(app); }); return; }
    if (act == "cookie_delete_domain") { delete_domain_cookies(app, p["domain"], [app]() { reload_if_on_cookies(app); }); return; }
    if (act == "clear_cookies") { clear_browser_cookies(app); app->cookie_domains.clear(); webkit_web_view_reload(view); return; }
    if (act == "index_remove") { remove_search_entry(app->search_index, p["url"]); webkit_web_view_reload(view); return; }
    if (act == "ext_save") { save_extension_file(p["name"], p["content"]); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "ext_toggle") { toggle_extension_entry(p["name"]); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "ext_delete") { delete_extension_entry(p["name"]); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "easylist_import") {
        app->last_easylist_msg = "Downloading & compiling EasyList...";
        import_easylist_from_url_async(app->filters, p["url"], [app](bool, const std::string& msg) {
            app->last_easylist_msg = msg;
            if (WebKitWebView* v = get_current_webview(app)) { const gchar* u = webkit_web_view_get_uri(v); if (u && starts_with(u, "sasy://extensions")) webkit_web_view_reload(v); }
        });
        webkit_web_view_reload(view); return;
    }
    if (act == "easylist_clear") { clear_custom_easylist(app->filters); app->last_easylist_msg = "Cleared."; webkit_web_view_reload(view); return; }
    if (act == "perm_delete") { delete_site_permission(app->db, p["origin"], p["perm"]); webkit_web_view_reload(view); return; }
    if (act == "perm_clear") { clear_site_permissions(app->db); webkit_web_view_reload(view); return; }
    if (act == "backup_export") { std::string e; bool ok = export_profile_backup(app->db, app->config_path, p["path"], e); app->last_backup_msg = ok ? ("Saved to " + p["path"]) : ("Failed: " + e); webkit_web_view_reload(view); return; }
    if (act == "backup_import") { std::string e; bool ok = import_profile_backup(app->db, get_config_dir(), p["path"], e); if (ok) { load_config(app->config, app->config_path); load_search_index(app->search_index, app->db); load_user_data(app->user_data, app->db); } app->last_backup_msg = ok ? "Restored!" : ("Failed: " + e); webkit_web_view_reload(view); return; }
    if (act == "save_password") { std::string m = app->config.pin_hash.empty() ? "default_master_key" : app->config.pin_hash; save_login(app->db, m, get_origin_from_url(p["origin"]), p["username"], p["password"]); webkit_web_view_reload(view); return; }
    if (act == "delete_password") { delete_login(app->db, p["origin"], p["username"]); webkit_web_view_reload(view); return; }
    if (act == "clear_passwords") { clear_all_logins(app->db); webkit_web_view_reload(view); return; }
}
