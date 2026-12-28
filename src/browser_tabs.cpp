#include "browser.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cstring>
#if defined(__GLIBC__)
#  include <malloc.h>
#endif

static const GtkTargetEntry kTabDragTargets[] = {
    { const_cast<char*>("SASYBROWSER_TAB_PTR"), GTK_TARGET_SAME_APP, 0 }
};

static std::string g_last_auto_mpv_url;

static std::string get_master_key(const BrowserApp* app) {
    return app->config.pin_hash.empty() ? "default_master_key" : app->config.pin_hash;
}

static bool should_use_mini_for_url(const BrowserApp* app, const std::string& url) {
    int rule = get_domain_engine_rule(app->config, url);
    if (rule == 1) return true;
    if (rule == 2) return false;
    return app->config.lite_mode;
}

static void update_lite_button_state(BrowserApp* app, bool is_mini) {
    if (!app->lite_btn) return;
    gtk_button_set_label(GTK_BUTTON(app->lite_btn), is_mini ? "Mini" : "Web");
    GtkStyleContext* sc = gtk_widget_get_style_context(app->lite_btn);
    if (is_mini) gtk_style_context_add_class(sc, "lite-on");
    else gtk_style_context_remove_class(sc, "lite-on");
}

static void apply_domain_zoom(BrowserApp* app, TabSlot* slot, const std::string& url) {
    if (!app || !slot || !starts_with(url, "http")) return;
    int z = get_site_zoom(app->db, url, 100);
    app->zoom_pct = z;
    if (slot->mini_view) mini_set_zoom(slot->mini_view, z);
    if (slot->web_view) webkit_web_view_set_zoom_level(slot->web_view, z / 100.0);
}

void update_tab_label(TabSlot* slot) {
    if (!slot || !slot->tab_label) return;
    std::string prefix;
    if (slot->loading) prefix += "↻ ";
    if (slot->incognito) prefix += "[INC] ";
    if (slot->sleeping) prefix += "[Zzz] ";
    else if (slot->mini_view) prefix += "[M] ";
    gtk_label_set_text(GTK_LABEL(slot->tab_label), (prefix + (slot->title.empty() ? "New Tab" : slot->title)).c_str());
}

void refresh_tab_strip_active(BrowserApp* app) {
    TabSlot* cur = get_current_tab(app);
    int adaptive_chars = std::max(4, 14 - static_cast<int>(app->tabs.size()) / 2);
    for (TabSlot* s : app->tabs) {
        if (s->tab_label) gtk_label_set_width_chars(GTK_LABEL(s->tab_label), adaptive_chars);
        if (!s->tab_pill) continue;
        GtkStyleContext* sc = gtk_widget_get_style_context(s->tab_pill);
        if (s == cur) gtk_style_context_add_class(sc, "tab-active");
        else gtk_style_context_remove_class(sc, "tab-active");
        if (s->incognito) gtk_style_context_add_class(sc, "tab-incognito");
    }
}

TabSlot* get_current_tab(BrowserApp* app) {
    if (!app->notebook) return nullptr;
    gint p = gtk_notebook_get_current_page(GTK_NOTEBOOK(app->notebook));
    if (p < 0) return nullptr;
    GtkWidget* page = gtk_notebook_get_nth_page(GTK_NOTEBOOK(app->notebook), p);
    return page ? static_cast<TabSlot*>(g_object_get_data(G_OBJECT(page), "tab-slot")) : nullptr;
}

WebKitWebView* get_current_webview(BrowserApp* app) {
    TabSlot* s = get_current_tab(app);
    return (s && !s->sleeping) ? s->web_view : nullptr;
}

void select_tab_slot(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot) return;
    gint p = gtk_notebook_page_num(GTK_NOTEBOOK(app->notebook), slot->container);
    if (p >= 0) gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), p);
    refresh_tab_strip_active(app);
}

void sync_toolbar_for_tab(BrowserApp* app, TabSlot* slot) {
    if (!slot) return;
    std::string shown_url = slot->url, shown_title = slot->title.empty() ? "New Tab" : slot->title;
    bool can_back = false, can_fwd = false, loading = slot->loading;
    gdouble progress = 0.0;

    if (!slot->sleeping && slot->web_view) {
        const gchar* u = webkit_web_view_get_uri(slot->web_view); if (u && *u) shown_url = u;
        const gchar* t = webkit_web_view_get_title(slot->web_view); if (t && *t) shown_title = t;
        can_back = webkit_web_view_can_go_back(slot->web_view);
        can_fwd = webkit_web_view_can_go_forward(slot->web_view);
        loading = webkit_web_view_is_loading(slot->web_view);
        progress = webkit_web_view_get_estimated_load_progress(slot->web_view);
        update_lite_button_state(app, false);
    } else if (!slot->sleeping && slot->mini_view) {
        if (!slot->mini_view->url.empty()) shown_url = slot->mini_view->url;
        if (!slot->mini_view->title.empty()) shown_title = slot->mini_view->title;
        can_back = mini_can_go_back(slot->mini_view);
        can_fwd = mini_can_go_forward(slot->mini_view);
        loading = slot->mini_view->loading;
        progress = loading ? 0.5 : 0.0;
        update_lite_button_state(app, true);
    } else {
        update_lite_button_state(app, should_use_mini_for_url(app, slot->url));
    }

    gtk_entry_set_text(GTK_ENTRY(app->url_entry), shown_url.c_str());
    std::string suf = slot->incognito ? " - Sasy-Browser (Incognito)" : " - Sasy-Browser";
    gtk_window_set_title(GTK_WINDOW(app->window), (shown_title + suf).c_str());
    gtk_widget_set_sensitive(app->back_btn, can_back);
    gtk_widget_set_sensitive(app->forward_btn, can_fwd);
    gtk_button_set_label(GTK_BUTTON(app->reload_btn), loading ? "✕" : "↻");
    update_star_button(app);
    refresh_tab_strip_active(app);

    if (loading && progress < 1.0) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), progress);
        gtk_widget_show(app->progress_bar);
    } else {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), 0.0);
        gtk_widget_hide(app->progress_bar);
    }
}

static void destroy_tab_engines(TabSlot* slot) {
    if (!slot) return;
    if (slot->web_view) {
        const gchar* u = webkit_web_view_get_uri(slot->web_view); if (u && *u) slot->url = u;
        const gchar* t = webkit_web_view_get_title(slot->web_view); if (t && *t) slot->title = t;
        gtk_widget_destroy(GTK_WIDGET(slot->web_view));
        slot->web_view = nullptr;
    }
    if (slot->mini_view) {
        if (!slot->mini_view->url.empty() && !starts_with(slot->mini_view->url, "sasy://action/"))
            slot->url = slot->mini_view->url;
        if (!slot->mini_view->title.empty()) slot->title = slot->mini_view->title;
        mini_view_destroy(slot->mini_view);
        slot->mini_view = nullptr;
    }
    slot->loading = false;
}

void teardown_web_context_if_unused(BrowserApp* app) {
    if (!app || !app->web_context) return;
    for (TabSlot* s : app->tabs) {
        if (!s->sleeping && s->web_view && !s->incognito) return;
    }
    g_object_unref(app->web_context);
    app->web_context = nullptr;
#if defined(__GLIBC__)
    malloc_trim(0);
#endif
    update_ram_button(app);
}

struct SwitchReq { BrowserApp* app; TabSlot* slot; bool use_mini; };
static gboolean do_switch_idle(gpointer data) {
    auto* req = static_cast<SwitchReq*>(data);
    if (std::find(req->app->tabs.begin(), req->app->tabs.end(), req->slot) != req->app->tabs.end()) {
        std::string target = req->slot->url;
        destroy_tab_engines(req->slot);
        req->slot->url = target;
        if (req->use_mini) trim_browser_ram(req->app, false);
        wake_tab(req->slot);
        sync_toolbar_for_tab(req->app, req->slot);
        schedule_sleep_inactive_tabs(req->app);
        teardown_web_context_if_unused(req->app);
        update_ram_button(req->app);
    }
    delete req;
    return G_SOURCE_REMOVE;
}
static void schedule_engine_switch(BrowserApp* app, TabSlot* slot, bool use_mini) {
    g_idle_add(do_switch_idle, new SwitchReq{app, slot, use_mini});
}

void sleep_tab(TabSlot* slot) {
    if (!slot || slot->sleeping || (!slot->web_view && !slot->mini_view)) return;
    destroy_tab_engines(slot);
    slot->placeholder = gtk_label_new(("Tab sleeping to save RAM\n" + slot->url).c_str());
    gtk_label_set_justify(GTK_LABEL(slot->placeholder), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(slot->container), slot->placeholder, TRUE, TRUE, 0);
    gtk_widget_show(slot->placeholder);
    slot->sleeping = true;
    update_tab_label(slot);
}

static gboolean sleep_inactive_tabs_idle(gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    app->sleep_idle_pending = false;
    if (app->config.tab_sleeping) {
        TabSlot* cur = get_current_tab(app);
        for (TabSlot* s : app->tabs) if (s != cur && !s->sleeping) sleep_tab(s);
    }
    teardown_web_context_if_unused(app);
    update_ram_button(app);
    return G_SOURCE_REMOVE;
}

void schedule_sleep_inactive_tabs(BrowserApp* app) {
    if (!app->sleep_idle_pending) { app->sleep_idle_pending = true; g_idle_add(sleep_inactive_tabs_idle, app); }
}

void navigate_current(BrowserApp* app, const std::string& raw_input) {
    TabSlot* slot = get_current_tab(app);
    if (!slot) return;
    std::string target = normalize_url(raw_input, app->config);
    if (app->config.auto_mpv_youtube && is_youtube_video_url(target)) { play_in_mpv(target); return; }
    slot->url = target;
    bool want_mini = should_use_mini_for_url(app, target);
    if (slot->sleeping || (!slot->web_view && !slot->mini_view)) wake_tab(slot);
    else if (want_mini && slot->web_view) { destroy_tab_engines(slot); slot->url = target; trim_browser_ram(app, false); wake_tab(slot); teardown_web_context_if_unused(app); }
    else if (!want_mini && slot->mini_view) { destroy_tab_engines(slot); slot->url = target; wake_tab(slot); }
    else if (slot->mini_view) mini_load_url(slot->mini_view, target, true);
    else if (slot->web_view) webkit_web_view_load_uri(slot->web_view, target.c_str());
    if (slot->web_view) gtk_widget_grab_focus(GTK_WIDGET(slot->web_view));
    else if (slot->mini_view) gtk_widget_grab_focus(slot->mini_view->text_view);
    sync_toolbar_for_tab(app, slot);
}

void close_tab_slot(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot) return;
    if (app->tabs.size() <= 1) {
        slot->url = app->config.home_url;
        if (slot->sleeping || (!slot->web_view && !slot->mini_view)) wake_tab(slot);
        else if (slot->mini_view) mini_load_url(slot->mini_view, app->config.home_url, true);
        else if (slot->web_view) webkit_web_view_load_uri(slot->web_view, app->config.home_url.c_str());
        return;
    }
    if (slot->mini_view) { mini_view_destroy(slot->mini_view); slot->mini_view = nullptr; }
    if (slot->tab_pill) { gtk_widget_destroy(slot->tab_pill); slot->tab_pill = nullptr; }
    gint p = gtk_notebook_page_num(GTK_NOTEBOOK(app->notebook), slot->container);
    app->tabs.erase(std::remove(app->tabs.begin(), app->tabs.end(), slot), app->tabs.end());
    if (p >= 0) gtk_notebook_remove_page(GTK_NOTEBOOK(app->notebook), p);
    delete slot;
    refresh_tab_strip_active(app);
    schedule_sleep_inactive_tabs(app);
}

void close_other_tabs(BrowserApp* app, TabSlot* keep) {
    if (!app || !keep) return;
    std::vector<TabSlot*> to_close;
    for (TabSlot* s : app->tabs) if (s != keep) to_close.push_back(s);
    for (TabSlot* s : to_close) close_tab_slot(app, s);
    select_tab_slot(app, keep);
}

void duplicate_tab_slot(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot) return;
    create_tab(app, slot->url.empty() ? app->config.home_url : slot->url, nullptr, slot->incognito);
}

void detach_tab_to_new_window(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot) return;
    gchar* exe = g_file_read_link("/proc/self/exe", nullptr);
    std::string bin = exe ? exe : "sasy-browser";
    g_free(exe);
    std::string url = slot->url.empty() ? app->config.home_url : slot->url;
    if (slot->incognito) {
        char* argv[] = { const_cast<char*>(bin.c_str()), const_cast<char*>("--incognito"),
                         const_cast<char*>(url.c_str()), nullptr };
        g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
    } else {
        char* argv[] = { const_cast<char*>(bin.c_str()), const_cast<char*>(url.c_str()), nullptr };
        g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
    }
    if (app->tabs.size() > 1) close_tab_slot(app, slot);
}

void reorder_tab_slot(BrowserApp* app, TabSlot* dragged, TabSlot* target) {
    if (!app || !dragged || !target || dragged == target) return;
    auto it_d = std::find(app->tabs.begin(), app->tabs.end(), dragged);
    auto it_t = std::find(app->tabs.begin(), app->tabs.end(), target);
    if (it_d == app->tabs.end() || it_t == app->tabs.end()) return;
    size_t dst_idx = static_cast<size_t>(std::distance(app->tabs.begin(), it_t));
    app->tabs.erase(it_d);
    if (dst_idx > app->tabs.size()) dst_idx = app->tabs.size();
    app->tabs.insert(app->tabs.begin() + static_cast<long>(dst_idx), dragged);
    for (size_t i = 0; i < app->tabs.size(); ++i) {
        TabSlot* s = app->tabs[i];
        if (s->tab_pill) gtk_box_reorder_child(GTK_BOX(app->tab_bar), s->tab_pill, static_cast<gint>(i));
        if (s->container) gtk_notebook_reorder_child(GTK_NOTEBOOK(app->notebook), s->container, static_cast<gint>(i));
    }
    refresh_tab_strip_active(app);
}

void zoom_current_tab(BrowserApp* app, int delta) {
    app->zoom_pct = (delta == 0) ? 100 : std::clamp(app->zoom_pct + delta, 60, 220);
    TabSlot* s = get_current_tab(app);
    if (s) {
        set_site_zoom(app->db, s->url, app->zoom_pct);
        if (s->mini_view) mini_set_zoom(s->mini_view, app->zoom_pct);
        if (s->web_view) webkit_web_view_set_zoom_level(s->web_view, app->zoom_pct / 100.0);
    }
}

void open_external_current(BrowserApp* app) {
    TabSlot* s = get_current_tab(app);
    if (s && (starts_with(s->url, "http://") || starts_with(s->url, "https://"))) open_externally(s->url, true);
}

void play_current_in_mpv(BrowserApp* app) {
    TabSlot* s = get_current_tab(app);
    if (s && (starts_with(s->url, "http://") || starts_with(s->url, "https://"))) play_in_mpv(s->url);
}

static void autofill_webkit_page(BrowserApp* app, WebKitWebView* view) {
    const gchar* raw = webkit_web_view_get_uri(view);
    if (!raw || (!starts_with(raw, "http://") && !starts_with(raw, "https://"))) return;
    std::string origin = get_origin_from_url(raw);
    std::string master = get_master_key(app);
    auto logins = get_logins_for_origin(app->db, master, origin);
    if (logins.empty()) return;

    if (logins.size() == 1) {
        std::string user = logins[0].username, pass = logins[0].password;
        std::string js =
            "(function(){var u=\"" + json_escape(user) + "\",p=\"" + json_escape(pass) + "\";"
            "var pws=document.querySelectorAll('input[type=\"password\"]');if(!pws.length)return;"
            "pws.forEach(function(x){if(!x.value){x.value=p;x.dispatchEvent(new Event('input',{bubbles:true}));}});"
            "var us=document.querySelectorAll('input[type=\"email\"],input[name*=\"user\" i],input[name*=\"mail\" i],input[name*=\"login\" i],input[autocomplete=\"username\"]');"
            "if(us.length&&!us[0].value){us[0].value=u;us[0].dispatchEvent(new Event('input',{bubbles:true}));}})();";
        webkit_web_view_evaluate_javascript(view, js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
    } else {
        // Multiple logins found for this domain: ask user which account to load
        show_choose_profile_prompt(app, origin, logins);
    }
}
static gboolean on_load_failed(WebKitWebView* view, WebKitLoadEvent, gchar* failing_uri, GError* error, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !error) return FALSE;
    if (g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED) ||
        g_error_matches(error, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE)) {
        return FALSE;
    }
    bool light = is_light_theme(slot->app->config);
    std::string bg = light ? "#f4f6f9" : "#0b0b0d", card = light ? "#ffffff" : "#16161a";
    std::string fg = light ? "#202124" : "#f1f3f4", muted = light ? "#5f6368" : "#9aa0a6";
    std::string acc = light ? "#1a73e8" : "#8ab4f8", bdr = light ? "#d8dde4" : "#2e2e36";
    std::string u = html_escape(failing_uri ? failing_uri : "");
    std::string msg = html_escape(error->message ? error->message : "Unable to load page.");

    std::string html =
        "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Connection Error</title>"
        "<style>body{margin:0;background:" + bg + ";color:" + fg + ";font-family:sans-serif;display:flex;align-items:center;justify-content:center;min-height:100vh}"
        ".c{max-width:520px;background:" + card + ";border:1px solid " + bdr + ";border-radius:18px;padding:30px}"
        "h1{margin:0 0 8px;font-size:24px}p{color:" + muted + ";word-break:break-word}"
        "a,button{display:inline-block;margin:8px 8px 0 0;padding:10px 18px;border-radius:999px;border:none;background:" + acc + ";color:" + bg + ";font-weight:600;text-decoration:none;cursor:pointer}"
        "a.s{background:" + card + ";color:" + fg + ";border:1px solid " + bdr + "}</style></head>"
        "<body><div class='c'><h1>Can't reach this page</h1><p><strong>" + u + "</strong></p><p>" + msg + "</p>"
        "<button onclick='location.href=\"" + u + "\"'>Retry</button>"
        "<a class='s' href='javascript:history.back()'>Go Back</a>"
        "<a class='s' href='sasy://home'>Home</a></div></body></html>";

    webkit_web_view_load_alternate_html(view, html.c_str(), failing_uri ? failing_uri : "about:blank", nullptr);
    return TRUE;
}

static gboolean on_load_failed_tls(WebKitWebView* view, gchar* failing_uri, GTlsCertificate* cert,
                                   GTlsCertificateFlags, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !failing_uri || !cert) return FALSE;
    GUri* gu = g_uri_parse(failing_uri, G_URI_FLAGS_NONE, nullptr);
    const char* host_raw = gu ? g_uri_get_host(gu) : nullptr;
    std::string host = host_raw ? host_raw : "";
    if (gu) g_uri_unref(gu);
    if (host.empty()) return FALSE;

    GtkWidget* dlg = gtk_message_dialog_new(
        GTK_WINDOW(slot->app->window), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE,
        "Untrusted TLS Certificate for %s", host.c_str());
    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dlg),
        "The security certificate for this site could not be verified.\nProceed only if you trust this network or self-signed certificate.");
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Go Back", GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Proceed (Temporary)", GTK_RESPONSE_ACCEPT);
    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    if (resp == GTK_RESPONSE_ACCEPT) {
        webkit_web_context_allow_tls_certificate_for_host(webkit_web_view_get_context(view), cert, host.c_str());
        webkit_web_view_load_uri(view, failing_uri);
    }
    return TRUE;
}

static void on_download_started(WebKitWebContext*, WebKitDownload* dl, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    WebKitURIRequest* req = webkit_download_get_request(dl);
    const gchar* raw = req ? webkit_uri_request_get_uri(req) : nullptr;
    std::string uri = raw ? raw : "";
    if (starts_with(uri, "http://") || starts_with(uri, "https://")) {
        webkit_download_cancel(dl);
        start_download(app->downloads, uri);
        update_dl_button(app);
        if (WebKitWebView* v = get_current_webview(app)) show_js_toast(v, "Download started!");
    }
}

static void on_uri_changed(WebKitWebView* view, GParamSpec*, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app) return;
    const gchar* u = webkit_web_view_get_uri(view);
    if (u && *u) slot->url = u;
    if (slot->app->config.auto_mpv_youtube && is_youtube_video_url(slot->url) && slot->url != g_last_auto_mpv_url) {
        g_last_auto_mpv_url = slot->url;
        play_in_mpv(slot->url);
        webkit_web_view_evaluate_javascript(view, "document.querySelectorAll('video').forEach(function(v){v.pause();v.src='';});",
                                            -1, nullptr, nullptr, nullptr, nullptr, nullptr);
    }
    apply_js_policy_for_view(slot->app, view);
    apply_domain_zoom(slot->app, slot, slot->url);
    if (slot == get_current_tab(slot->app)) {
        gtk_entry_set_text(GTK_ENTRY(slot->app->url_entry), slot->url.c_str());
        update_star_button(slot->app);
    }
}

static void on_title_changed(WebKitWebView* view, GParamSpec*, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app) return;
    const gchar* t = webkit_web_view_get_title(view);
    slot->title = (t && *t) ? t : "New Tab";
    update_tab_label(slot);
    if (slot == get_current_tab(slot->app))
        gtk_window_set_title(GTK_WINDOW(slot->app->window), (slot->title + (slot->incognito ? " - Sasy-Browser (Incognito)" : " - Sasy-Browser")).c_str());
}

static void on_progress_changed(WebKitWebView* view, GParamSpec*, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || slot != get_current_tab(slot->app)) return;
    gdouble p = webkit_web_view_get_estimated_load_progress(view);
    if (webkit_web_view_is_loading(view) && p < 1.0) { gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(slot->app->progress_bar), p); gtk_widget_show(slot->app->progress_bar); }
    else gtk_widget_hide(slot->app->progress_bar);
}

static void on_load_changed(WebKitWebView* view, WebKitLoadEvent event, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app) return;
    slot->loading = (event != WEBKIT_LOAD_FINISHED);
    update_tab_label(slot);
    if (event == WEBKIT_LOAD_STARTED || event == WEBKIT_LOAD_COMMITTED) apply_js_policy_for_view(slot->app, view);
    if (event == WEBKIT_LOAD_FINISHED) {
        apply_domain_zoom(slot->app, slot, slot->url);
        if (!slot->incognito) {
            index_loaded_page(slot->app, view);
            autofill_webkit_page(slot->app, view);
        }
        update_ram_button(slot->app);
    }
    if (slot == get_current_tab(slot->app)) sync_toolbar_for_tab(slot->app, slot);
}

static void on_wk_ctx_dl(GSimpleAction*, GVariant*, gpointer d) {
    auto* s = static_cast<TabSlot*>(d);
    if (const char* u = static_cast<const char*>(g_object_get_data(G_OBJECT(s->web_view), "ctx-link"))) {
        start_download(s->app->downloads, u); update_dl_button(s->app);
    }
}
static void on_wk_ctx_mini(GSimpleAction*, GVariant*, gpointer d) {
    auto* s = static_cast<TabSlot*>(d);
    if (const char* u = static_cast<const char*>(g_object_get_data(G_OBJECT(s->web_view), "ctx-link"))) {
        TabSlot* nt = create_tab(s->app, u, nullptr, s->incognito);
        schedule_engine_switch(s->app, nt, true);
    }
}
static void on_wk_ctx_mpv(GSimpleAction*, GVariant*, gpointer d) {
    auto* s = static_cast<TabSlot*>(d);
    if (const char* u = static_cast<const char*>(g_object_get_data(G_OBJECT(s->web_view), "ctx-link"))) play_in_mpv(u);
}

static gboolean on_webview_context_menu(WebKitWebView* view, WebKitContextMenu* menu,
                                        GdkEvent*, WebKitHitTestResult* hit, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (hit && webkit_hit_test_result_context_is_link(hit)) {
        const gchar* uri = webkit_hit_test_result_get_link_uri(hit);
        if (uri && (starts_with(uri, "http://") || starts_with(uri, "https://"))) {
            g_object_set_data_full(G_OBJECT(view), "ctx-link", g_strdup(uri), g_free);
            webkit_context_menu_append(menu, webkit_context_menu_item_new_separator());
            auto add_act = [&](const char* id, const char* lbl, GCallback cb) {
                GSimpleAction* a = g_simple_action_new(id, nullptr);
                g_signal_connect(a, "activate", cb, slot);
                webkit_context_menu_append(menu, webkit_context_menu_item_new_from_gaction(G_ACTION(a), lbl, nullptr));
                g_object_unref(a);
            };
            add_act("mb-dl", "Download Link", G_CALLBACK(on_wk_ctx_dl));
            add_act("mb-mini", "Open Link in MiniEngine", G_CALLBACK(on_wk_ctx_mini));
            add_act("mb-mpv", "Play Video in mpv", G_CALLBACK(on_wk_ctx_mpv));
        }
    }
    return FALSE;
}

static void on_tab_select_clicked(GtkButton*, gpointer d) { auto* s = static_cast<TabSlot*>(d); if (s && s->app) select_tab_slot(s->app, s); }
static void on_close_tab_clicked(GtkButton*, gpointer d) { auto* s = static_cast<TabSlot*>(d); if (s && s->app) close_tab_slot(s->app, s); }
static GtkWidget* on_create_webview(WebKitWebView* v, WebKitNavigationAction*, gpointer d) {
    auto* s = static_cast<TabSlot*>(d);
    return GTK_WIDGET(create_tab(s->app, "", v, s->incognito)->web_view);
}

static void show_tab_context_menu(TabSlot* slot, GdkEventButton* ev) {
    GtkWidget* menu = gtk_menu_new();
    auto add = [&](const char* lbl, std::function<void()> fn) {
        GtkWidget* it = gtk_menu_item_new_with_label(lbl);
        auto* fp = new std::function<void()>(std::move(fn));
        g_signal_connect(it, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer p) { (*static_cast<std::function<void()>*>(p))(); }), fp);
        g_signal_connect(it, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer p) { delete static_cast<std::function<void()>*>(p); }), fp);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), it);
    };
    BrowserApp* app = slot->app;
    add("New Tab", [app]() { create_tab(app, app->config.home_url); });
    add("New Incognito Tab", [app]() { create_tab(app, app->config.home_url, nullptr, true); });
    add("Reload Tab", [app, slot]() { select_tab_slot(app, slot); if (slot->mini_view) mini_reload(slot->mini_view); else if (slot->web_view) webkit_web_view_reload(slot->web_view); });
    add("Duplicate Tab", [app, slot]() { duplicate_tab_slot(app, slot); });
    add("Move to New Window", [app, slot]() { detach_tab_to_new_window(app, slot); });
    add("Switch Mini / WebKit", [app, slot]() { select_tab_slot(app, slot); switch_current_tab_engine(app, !(slot->mini_view != nullptr)); });
    add("Sleep Tab (Free RAM)", [app, slot]() { if (slot != get_current_tab(app)) sleep_tab(slot); teardown_web_context_if_unused(app); update_ram_button(app); });
    add("Close Tab", [app, slot]() { close_tab_slot(app, slot); });
    add("Close Other Tabs", [app, slot]() { close_other_tabs(app, slot); });
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), reinterpret_cast<GdkEvent*>(ev));
}

static gboolean on_tab_button_press(GtkWidget*, GdkEventButton* ev, gpointer d) {
    auto* s = static_cast<TabSlot*>(d);
    if (!s || !s->app) return FALSE;
    if (ev->button == 2) { close_tab_slot(s->app, s); return TRUE; }
    if (ev->button == 3) { show_tab_context_menu(s, ev); return TRUE; }
    return FALSE;
}

static void on_tab_drag_get(GtkWidget*, GdkDragContext*, GtkSelectionData* data, guint, guint, gpointer d) {
    auto* s = static_cast<TabSlot*>(d);
    gtk_selection_data_set(data, gdk_atom_intern_static_string("SASYBROWSER_TAB_PTR"), 8, reinterpret_cast<const guchar*>(&s), sizeof(s));
}
static void on_tab_drag_recv(GtkWidget*, GdkDragContext*, gint, gint, GtkSelectionData* data, guint, guint, gpointer d) {
    auto* t = static_cast<TabSlot*>(d);
    if (!t || !t->app || gtk_selection_data_get_length(data) != sizeof(TabSlot*)) return;
    TabSlot* dragged = nullptr;
    std::memcpy(&dragged, gtk_selection_data_get_data(data), sizeof(dragged));
    reorder_tab_slot(t->app, dragged, t);
}

WebKitWebContext* ensure_web_context(BrowserApp* app, bool incognito) {
    WebKitWebContext*& ctx_ref = incognito ? app->incognito_context : app->web_context;
    if (ctx_ref) return ctx_ref;
    if (app->config.low_ram_jit) g_setenv("JSC_useJIT", "false", TRUE);
    else g_unsetenv("JSC_useJIT");

    WebKitMemoryPressureSettings* mps = webkit_memory_pressure_settings_new();
    webkit_memory_pressure_settings_set_memory_limit(mps, 120);
    webkit_memory_pressure_settings_set_strict_threshold(mps, 0.85);
    webkit_memory_pressure_settings_set_conservative_threshold(mps, 0.60);
    webkit_memory_pressure_settings_set_poll_interval(mps, 5.0);
    webkit_memory_pressure_settings_set_kill_threshold(mps, 0.0);
    if (!incognito) webkit_website_data_manager_set_memory_pressure_settings(mps);

    ctx_ref = incognito ? webkit_web_context_new_ephemeral()
                        : WEBKIT_WEB_CONTEXT(g_object_new(WEBKIT_TYPE_WEB_CONTEXT, "memory-pressure-settings", mps, nullptr));
    webkit_memory_pressure_settings_free(mps);

    webkit_web_context_set_cache_model(ctx_ref, WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
    webkit_web_context_set_spell_checking_enabled(ctx_ref, FALSE);
    webkit_web_context_register_uri_scheme(ctx_ref, "sasy", on_mybrowser_scheme, app, nullptr);
    g_signal_connect(ctx_ref, "download-started", G_CALLBACK(on_download_started), app);

    WebKitSecurityManager* sec = webkit_web_context_get_security_manager(ctx_ref);
    webkit_security_manager_register_uri_scheme_as_secure(sec, "sasy");
    webkit_security_manager_register_uri_scheme_as_local(sec, "sasy");
    if (!incognito) init_content_filters(app->filters, [app]() { apply_policies_all_tabs(app); });
    return ctx_ref;
}

void wake_tab(TabSlot* slot, WebKitWebView* related_view) {
    if (!slot || !slot->app) return;
    BrowserApp* app = slot->app;
    if (slot->placeholder) { gtk_widget_destroy(slot->placeholder); slot->placeholder = nullptr; }

    std::string target = normalize_url(slot->url.empty() ? app->config.home_url : slot->url, app->config);
    if (!related_view && !slot->url.empty()) slot->url = target;
    if (!related_view && app->config.auto_mpv_youtube && is_youtube_video_url(target)) play_in_mpv(target);

    if (!related_view && should_use_mini_for_url(app, target)) {
        MiniCallbacks cb;
        cb.on_state_changed = [slot](const std::string& url, const std::string& title, bool loading) {
            slot->loading = loading;
            if (!url.empty() && !starts_with(url, "sasy://action/")) slot->url = url;
            if (!title.empty()) slot->title = title;
            update_tab_label(slot);
            if (slot == get_current_tab(slot->app)) sync_toolbar_for_tab(slot->app, slot);
            update_ram_button(slot->app);
        };
        cb.on_link_clicked = [slot](const std::string& href) {
            if (href == "sasy://action/open-webkit") { switch_current_tab_engine(slot->app, false); return; }
            if (starts_with(href, "sasy://action/")) { render_mini_internal_page(slot->app, slot->mini_view, href); return; }
            if (slot->app->config.auto_mpv_youtube && is_youtube_video_url(href)) { play_in_mpv(href); return; }
            slot->url = href;
            if (!should_use_mini_for_url(slot->app, href)) { schedule_engine_switch(slot->app, slot, false); return; }
            mini_load_url(slot->mini_view, href, true);
        };
        cb.on_open_new_tab = [app, slot](const std::string& href) { create_tab(app, href, nullptr, slot->incognito); };
        cb.on_download_link = [app](const std::string& href) { start_download(app->downloads, href); update_dl_button(app); };
        cb.on_toggle_bookmark = [app, slot]() { toggle_bookmark(app->user_data, slot->url, slot->title); update_star_button(app); };
        cb.on_open_find = [app]() { toggle_find_bar(app); };
        cb.on_get_login = [app](const std::string& url, std::string& u, std::string& p) {
            return get_login(app->db, get_master_key(app), get_origin_from_url(url), u, p);
        };
        cb.on_page_loaded = [app, slot](const std::string& url, const std::string& title, const std::string& snippet) {
            if (!slot->incognito) {
                record_history(app->user_data, url, title);
                upsert_search_entry(app->search_index, url, title, snippet, "", true);
            }
        };
        cb.on_render_internal = [app, slot](const std::string& uri) {
            return render_mini_internal_page(app, slot->mini_view, uri);
        };

        int z = get_site_zoom(app->db, target, app->zoom_pct);
        slot->mini_view = mini_view_create(is_light_theme(app->config), z, app->config.mini_images, slot->incognito, std::move(cb));
        slot->sleeping = false;
        gtk_box_pack_start(GTK_BOX(slot->container), slot->mini_view->scroller, TRUE, TRUE, 0);
        update_tab_label(slot);
        mini_load_url(slot->mini_view, target, true);
        return;
    }

    WebKitWebContext* ctx = ensure_web_context(app, slot->incognito);
    GtkWidget* w = nullptr;
    WebKitUserContentManager* ucm = nullptr;
    if (related_view) w = webkit_web_view_new_with_related_view(related_view);
    else {
        ucm = webkit_user_content_manager_new();
        webkit_user_content_manager_register_script_message_handler(ucm, "sasy");
        webkit_user_content_manager_register_script_message_handler(ucm, "sasyext");
        apply_ucm_policies(app, ucm);
        w = GTK_WIDGET(g_object_new(WEBKIT_TYPE_WEB_VIEW, "web-context", ctx, "user-content-manager", ucm, nullptr));
    }

    slot->web_view = WEBKIT_WEB_VIEW(w); slot->sleeping = false;
    if (ucm) { g_signal_connect(ucm, "script-message-received::sasy", G_CALLBACK(on_script_message), slot); g_object_unref(ucm); }
        g_signal_connect(ucm, "script-message-received::sasyext", G_CALLBACK(on_ext_script_message), slot);
    apply_webview_background(app, slot->web_view);
    apply_domain_zoom(app, slot, target);

    WebKitSettings* st = webkit_web_view_get_settings(slot->web_view);
    webkit_settings_set_enable_javascript(st, (starts_with(slot->url, "sasy://") || app->config.js_enabled) ? TRUE : FALSE);
    webkit_settings_set_enable_page_cache(st, FALSE);
    webkit_settings_set_enable_webgl(st, FALSE);
    webkit_settings_set_enable_smooth_scrolling(st, FALSE);
    webkit_settings_set_enable_media_stream(st, FALSE);
    webkit_settings_set_enable_webaudio(st, TRUE);
    webkit_settings_set_enable_webrtc(st, FALSE);
    webkit_settings_set_enable_encrypted_media(st, TRUE);
    webkit_settings_set_hardware_acceleration_policy(st, WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);

    g_signal_connect(slot->web_view, "notify::uri", G_CALLBACK(on_uri_changed), slot);
    g_signal_connect(slot->web_view, "notify::title", G_CALLBACK(on_title_changed), slot);
    g_signal_connect(slot->web_view, "notify::estimated-load-progress", G_CALLBACK(on_progress_changed), slot);
    g_signal_connect(slot->web_view, "load-changed", G_CALLBACK(on_load_changed), slot);
    g_signal_connect(slot->web_view, "load-failed", G_CALLBACK(on_load_failed), slot);
    g_signal_connect(slot->web_view, "load-failed-with-tls-errors", G_CALLBACK(on_load_failed_tls), slot);
    g_signal_connect(slot->web_view, "create", G_CALLBACK(on_create_webview), slot);
    g_signal_connect(slot->web_view, "context-menu", G_CALLBACK(on_webview_context_menu), slot);

    gtk_box_pack_start(GTK_BOX(slot->container), w, TRUE, TRUE, 0);
    gtk_widget_show(w);
    update_tab_label(slot);
    if (!related_view && !slot->url.empty()) webkit_web_view_load_uri(slot->web_view, target.c_str());
}

void switch_current_tab_engine(BrowserApp* app, bool use_mini) {
    TabSlot* slot = get_current_tab(app);
    bool is_ext = slot && (starts_with(slot->url, "http://") || starts_with(slot->url, "https://"));
    if (is_ext && app->config.auto_engine) set_domain_engine_rule(app->config, slot->url, use_mini);
    else app->config.lite_mode = use_mini;
    save_config(app->config, app->config_path);
    update_lite_button_state(app, use_mini);
    if (slot) schedule_engine_switch(app, slot, use_mini);
}

TabSlot* create_tab(BrowserApp* app, const std::string& url, WebKitWebView* related_view, bool incognito) {
    auto* slot = new TabSlot();
    slot->app = app; slot->url = url; slot->incognito = incognito;
    slot->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_object_set_data(G_OBJECT(slot->container), "tab-slot", slot);

    slot->tab_pill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(slot->tab_pill), "tab-pill");

    GtkWidget* sel_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(sel_btn), GTK_RELIEF_NONE);
    slot->tab_label = gtk_label_new("New Tab");
    gtk_label_set_ellipsize(GTK_LABEL(slot->tab_label), PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(slot->tab_label), 12);
    gtk_label_set_max_width_chars(GTK_LABEL(slot->tab_label), 20);
    gtk_container_add(GTK_CONTAINER(sel_btn), slot->tab_label);
    g_signal_connect(sel_btn, "clicked", G_CALLBACK(on_tab_select_clicked), slot);
    g_signal_connect(sel_btn, "button-press-event", G_CALLBACK(on_tab_button_press), slot);

    gtk_drag_source_set(sel_btn, GDK_BUTTON1_MASK, kTabDragTargets, 1, GDK_ACTION_MOVE);
    gtk_drag_dest_set(slot->tab_pill, GTK_DEST_DEFAULT_ALL, kTabDragTargets, 1, GDK_ACTION_MOVE);
    g_signal_connect(sel_btn, "drag-data-get", G_CALLBACK(on_tab_drag_get), slot);
    g_signal_connect(slot->tab_pill, "drag-data-received", G_CALLBACK(on_tab_drag_recv), slot);

    GtkWidget* close_btn = gtk_button_new_with_label("×");
    gtk_button_set_relief(GTK_BUTTON(close_btn), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(close_btn), "tab-close");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_close_tab_clicked), slot);

    gtk_box_pack_start(GTK_BOX(slot->tab_pill), sel_btn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(slot->tab_pill), close_btn, FALSE, FALSE, 0);
    gtk_widget_show_all(slot->tab_pill);
    gtk_widget_show(slot->container);

    app->tabs.push_back(slot);
    gtk_box_pack_start(GTK_BOX(app->tab_bar), slot->tab_pill, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(app->tab_bar), slot->tab_pill, static_cast<gint>(app->tabs.size()) - 1);

    wake_tab(slot, related_view);
    gint page = gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), slot->container, nullptr);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), page);
    sync_toolbar_for_tab(app, slot);
    schedule_sleep_inactive_tabs(app);
    return slot;
}

void cleanup_browser_app(BrowserApp* app) {
    if (app->ram_timer_id) { g_source_remove(app->ram_timer_id); app->ram_timer_id = 0; }
    free_download_manager(app->downloads);
    for (TabSlot* s : app->tabs) {
        if (s->mini_view) { mini_view_destroy(s->mini_view); s->mini_view = nullptr; }
        delete s;
    }
    app->tabs.clear();
    free_content_filters(app->filters);
    if (app->web_context) { g_object_unref(app->web_context); app->web_context = nullptr; }
    if (app->incognito_context) { g_object_unref(app->incognito_context); app->incognito_context = nullptr; }
    db_close(app->db);
}
