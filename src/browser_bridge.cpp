#include "browser.hpp"
#include "utils.hpp"
#include <sstream>

void index_loaded_page(BrowserApp*, WebKitWebView*) {}

void on_mybrowser_scheme(WebKitURISchemeRequest* request, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    const gchar* u = webkit_uri_scheme_request_get_uri(request);
    std::string html = render_info_sasy_page(app, u ? u : "info://sasy.browser/");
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

    if (act == "prompt_save_login" && !slot->incognito) {
        std::string o = p["origin"], u = p["u"], pass = p["p"], eu, ep;
        std::string m = app->config.pin_hash.empty() ? "default_master_key" : app->config.pin_hash;
        if (!get_login(app->db, m, o, eu, ep) || eu != u || ep != pass) show_save_login_prompt(app, o, u, pass);
        return;
    }
    if (act == "zap_add" && (starts_with(cur, "http://") || starts_with(cur, "https://"))) {
        add_zapped_element(app->db, p["domain"], p["selector"]);
        apply_policies_all_tabs(app);
        return;
    }
    if (!starts_with(cur, "info://")) return;

    if (act == "zap_remove") { remove_zapped_element(app->db, p["domain"], p["selector"]); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "zap_clear_all") { clear_zapped_elements(app->db); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "adblock_toggle") { app->config.adblock_enabled = !app->config.adblock_enabled; save_config(app->config, app->config_path); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "adblock_wl_add") { set_domain_whitelisted(app->db, p["domain"], true); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "adblock_wl_remove") { set_domain_whitelisted(app->db, p["domain"], false); apply_policies_all_tabs(app); webkit_web_view_reload(view); return; }
    if (act == "clear_cookies") { clear_browser_cookies(app); webkit_web_view_reload(view); return; }
}
