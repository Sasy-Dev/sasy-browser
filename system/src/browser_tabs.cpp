#include "browser.hpp"
static void sleep_tab(TabSlot* slot);
#include "mini_engine.hpp"
#include "utils.hpp"
#include <algorithm>
#include <cstring>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

static const GtkTargetEntry kTabDragTargets[] = {
    { const_cast<char*>("SASYBROWSER_TAB_PTR"), GTK_TARGET_SAME_APP, 0 }
};

static void apply_domain_zoom(BrowserApp* app, TabSlot* slot, const std::string& url) {
    if (!app || !slot || !slot->web_view || !starts_with(url, "http")) return;
    int z = get_site_zoom(app->db, url, 100);
    app->zoom_pct = z;
    webkit_web_view_set_zoom_level(slot->web_view, z / 100.0);
}

static void apply_tab_policies(BrowserApp* app, WebKitWebView* view, const std::string& url) {
    if (!app || !view) return;
    bool allow_js = !app->config.disable_js || starts_with(url, "info://");
    if (WebKitSettings* st = webkit_web_view_get_settings(view)) {
        webkit_settings_set_enable_javascript(st, allow_js ? TRUE : FALSE);
        webkit_settings_set_enable_javascript_markup(st, allow_js ? TRUE : FALSE);
        webkit_settings_set_enable_webaudio(st, TRUE);
        webkit_settings_set_enable_encrypted_media(st, TRUE);
        webkit_settings_set_auto_load_images(st, !app->config.block_images || starts_with(url, "info://"));
    }
    std::string dom = extract_domain(url);
    bool wl = !dom.empty() && (is_domain_whitelisted(app->db, dom) || is_domain_whitelisted(app->db, "www." + dom));
    apply_content_filters(app->filters, webkit_web_view_get_user_content_manager(view), app->config.adblock_enabled && !wl, app->config.mini_mode);
}

static gboolean on_load_failed(WebKitWebView* view, WebKitLoadEvent, gchar* failing_uri, GError* error, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !error) return FALSE;
    if (g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED) ||
        g_error_matches(error, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE)) return FALSE;
    bool light = is_light_theme(slot->app->config);
    std::string bg = light ? "#f4f6f9" : "#0b0b0d", card = light ? "#ffffff" : "#16161a";
    std::string fg = light ? "#202124" : "#f1f3f4", muted = light ? "#5f6368" : "#9aa0a6";
    std::string acc = light ? "#1a73e8" : "#8ab4f8", bdr = light ? "#d8dde4" : "#2e2e36";
    std::string u = html_escape(failing_uri ? failing_uri : ""), msg = html_escape(error->message ? error->message : "Unable to load page.");
    std::string html =
        "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Connection Error</title><style>"
        "body{margin:0;background:" + bg + ";color:" + fg + ";font-family:sans-serif;display:flex;align-items:center;justify-content:center;min-height:100vh}"
        ".c{max-width:520px;background:" + card + ";border:1px solid " + bdr + ";border-radius:18px;padding:30px}"
        "a,button{display:inline-block;margin:8px 8px 0 0;padding:10px 18px;border-radius:999px;border:none;background:" + acc + ";color:" + bg + ";font-weight:600;text-decoration:none;cursor:pointer}"
        "a.s{background:" + card + ";color:" + fg + ";border:1px solid " + bdr + "}</style></head><body><div class='c'><h1>Can't reach this page</h1>"
        "<p style='color:" + muted + "'><strong>" + u + "</strong></p><p style='color:" + muted + "'>" + msg + "</p>"
        "<button onclick='location.href=\"" + u + "\"'>Retry</button><a class='s' href='javascript:history.back()'>Go Back</a>"
        "<a class='s' href='https://www.bing.com'>Home</a></div></body></html>";
    webkit_web_view_load_alternate_html(view, html.c_str(), failing_uri ? failing_uri : "about:blank", nullptr);
    return TRUE;
}

static gboolean on_load_failed_tls(WebKitWebView* view, gchar* failing_uri, GTlsCertificate* cert, GTlsCertificateFlags, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !failing_uri || !cert) return FALSE;
    GUri* gu = g_uri_parse(failing_uri, G_URI_FLAGS_NONE, nullptr);
    const char* hr = gu ? g_uri_get_host(gu) : nullptr;
    std::string host = hr ? hr : "";
    if (gu) g_uri_unref(gu);
    if (host.empty()) return FALSE;

    GtkWidget* dlg = gtk_message_dialog_new(GTK_WINDOW(slot->app->window), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE,
                                            "Untrusted TLS Certificate for %s", host.c_str());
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

static gboolean on_web_process_crashed(WebKitWebView* view, WebKitWebProcessTerminationReason, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app) return FALSE;
    slot->loading = false; update_tab_label(slot);
    bool light = is_light_theme(slot->app->config);
    std::string bg = light ? "#f4f6f9" : "#0b0b0d", card = light ? "#ffffff" : "#16161a";
    std::string fg = light ? "#202124" : "#f1f3f4", muted = light ? "#5f6368" : "#9aa0a6";
    std::string acc = light ? "#1a73e8" : "#8ab4f8", bdr = light ? "#d8dde4" : "#2e2e36";
    std::string btn_fg = light ? "#ffffff" : "#0b0b0d";
    std::string html =
        "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Tab Crashed</title><style>"
        "body{margin:0;background:" + bg + ";color:" + fg + ";font-family:sans-serif;display:flex;align-items:center;justify-content:center;min-height:100vh}"
        ".c{max-width:460px;background:" + card + ";border:1px solid " + bdr + ";border-radius:18px;padding:26px;text-align:center}"
        "button{padding:9px 20px;border-radius:999px;border:none;background:" + acc + ";color:" + btn_fg + ";font-weight:700;cursor:pointer}</style></head>"
        "<body><div class='c'><h2>Page Unresponsive</h2><p style='color:" + muted + "'>This tab stopped responding.</p>"
        "<button onclick='location.reload()'>Reload Tab</button></div></body></html>";
    webkit_web_view_load_alternate_html(view, html.c_str(), slot->url.c_str(), nullptr);
    return TRUE;
}

static void on_download_started(WebKitWebContext*, WebKitDownload* dl, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    WebKitURIRequest* req = webkit_download_get_request(dl);
    const gchar* raw = req ? webkit_uri_request_get_uri(req) : nullptr;
    std::string uri = raw ? raw : "";
    if (starts_with(uri, "http://") || starts_with(uri, "https://")) {
        webkit_download_cancel(dl); start_download(app->downloads, uri); update_dl_button(app);
        if (WebKitWebView* v = get_current_webview(app)) show_js_toast(v, "Download started!");
    }
}

static void on_uri_changed(WebKitWebView* view, GParamSpec*, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app) return;
    const gchar* u = webkit_web_view_get_uri(view);
    if (u && *u) {
        slot->url = u;
        apply_tab_policies(slot->app, view, slot->url);
        update_tab_label(slot);
    }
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

static void on_audio_changed(WebKitWebView* view, GParamSpec*, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot) return;
    slot->playing_audio = webkit_web_view_is_playing_audio(view) != FALSE;
    update_tab_label(slot);
}

static gboolean on_permission_request(WebKitWebView* view, WebKitPermissionRequest* req, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !req) return FALSE;
    const gchar* raw = webkit_web_view_get_uri(view);
    std::string origin = get_origin_from_url(raw ? raw : "");
    if (origin.empty()) { webkit_permission_request_deny(req); return TRUE; }
    std::string ptype = "media";
    if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(req)) ptype = "geolocation";
    else if (WEBKIT_IS_NOTIFICATION_PERMISSION_REQUEST(req)) ptype = "notifications";
    else if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(req)) {
        auto* um = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(req);
        if (webkit_user_media_permission_is_for_video_device(um)) ptype = "camera";
        else if (webkit_user_media_permission_is_for_audio_device(um)) ptype = "microphone";
    }
    int saved = get_site_permission(slot->app->db, origin, ptype);
    if (saved == 1) { webkit_permission_request_allow(req); return TRUE; }
    if (saved == 0) { webkit_permission_request_deny(req); return TRUE; }
    GtkWidget* dlg = gtk_message_dialog_new(GTK_WINDOW(slot->app->window), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
                                            "%s requests %s permission", origin.c_str(), ptype.c_str());
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Deny", 0);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Always Deny", 1);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Allow Once", 2);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Always Allow", 3);
    gint r = gtk_dialog_run(GTK_DIALOG(dlg)); gtk_widget_destroy(dlg);
    if (r == 1) { set_site_permission(slot->app->db, origin, ptype, false); webkit_permission_request_deny(req); }
    else if (r == 2) webkit_permission_request_allow(req);
    else if (r == 3) { set_site_permission(slot->app->db, origin, ptype, true); webkit_permission_request_allow(req); }
    else webkit_permission_request_deny(req);
    return TRUE;
}

static void on_progress_changed(WebKitWebView* view, GParamSpec*, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || slot != get_current_tab(slot->app)) return;
    gdouble p = webkit_web_view_get_estimated_load_progress(view);
    if (webkit_web_view_is_loading(view) && p < 1.0) { gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(slot->app->progress_bar), p); gtk_widget_show(slot->app->progress_bar); }
    else gtk_widget_hide(slot->app->progress_bar);
}

static void on_load_changed(WebKitWebView*, WebKitLoadEvent event, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app) return;
    slot->loading = (event != WEBKIT_LOAD_FINISHED);
    update_tab_label(slot);
    if (event == WEBKIT_LOAD_FINISHED) {
        apply_domain_zoom(slot->app, slot, slot->url);
        update_ram_button(slot->app);
    }
    if (slot == get_current_tab(slot->app)) sync_toolbar_for_tab(slot->app, slot);
}

static void on_wk_ctx_dl(GSimpleAction*, GVariant*, gpointer d) {
    auto* s = static_cast<TabSlot*>(d);
    if (s->web_view) if (const char* u = static_cast<const char*>(g_object_get_data(G_OBJECT(s->web_view), "ctx-link"))) {
        start_download(s->app->downloads, u); update_dl_button(s->app);
    }
}

static gboolean on_webview_context_menu(WebKitWebView* view, WebKitContextMenu* menu,
                                        GdkEvent*, WebKitHitTestResult* hit, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (hit && webkit_hit_test_result_context_is_link(hit)) {
        const gchar* uri = webkit_hit_test_result_get_link_uri(hit);
        if (uri && (starts_with(uri, "http://") || starts_with(uri, "https://"))) {
            g_object_set_data_full(G_OBJECT(view), "ctx-link", g_strdup(uri), g_free);
            webkit_context_menu_append(menu, webkit_context_menu_item_new_separator());
            GSimpleAction* a = g_simple_action_new("sasy-dl", nullptr);
            g_signal_connect(a, "activate", G_CALLBACK(on_wk_ctx_dl), slot);
            webkit_context_menu_append(menu, webkit_context_menu_item_new_from_gaction(G_ACTION(a), "Download Link", nullptr));
            g_object_unref(a);
        }
    }
    GSimpleAction* za = g_simple_action_new("sasy-zap", nullptr);
    g_signal_connect(za, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer d){ trigger_element_zapper(static_cast<TabSlot*>(d)->app); }), slot);
    webkit_context_menu_append(menu, webkit_context_menu_item_new_from_gaction(G_ACTION(za), "Zap Element", nullptr));
    g_object_unref(za);
    std::string d_cur = extract_domain(slot->url);
    if (!d_cur.empty()) {
        bool is_wl = is_domain_whitelisted(slot->app->db, d_cur);
        GSimpleAction* aa = g_simple_action_new("sasy-adb", nullptr);
        g_signal_connect(aa, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer d){ auto* s = static_cast<TabSlot*>(d); std::string dom = extract_domain(s->url); if (!dom.empty()) { bool wl = is_domain_whitelisted(s->app->db, dom); set_domain_whitelisted(s->app->db, dom, !wl); apply_policies_all_tabs(s->app); if (s->web_view) webkit_web_view_reload(s->web_view); } }), slot);
        webkit_context_menu_append(menu, webkit_context_menu_item_new_from_gaction(G_ACTION(aa), is_wl ? "Resume Adblock on this site" : "Pause Adblock on this site", nullptr));
        g_object_unref(aa);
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
    add("Reload Tab", [app, slot]() { select_tab_slot(app, slot); if (slot->mini_view) mini_view_reload(slot->mini_view); else if (slot->web_view) webkit_web_view_reload(slot->web_view); });
    add("Duplicate Tab", [app, slot]() { duplicate_tab_slot(app, slot); });
    add("Sleep Tab (Free RAM)", [slot]() { sleep_tab(slot); });
    add("Move to New Window", [app, slot]() { detach_tab_to_new_window(app, slot); });
    if (slot->web_view) add(slot->muted ? "Unmute Tab" : "Mute Tab", [slot]() { slot->muted = !slot->muted; webkit_web_view_set_is_muted(slot->web_view, slot->muted ? TRUE : FALSE); update_tab_label(slot); });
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

static bool should_use_mini(const BrowserApp* app, const TabSlot* slot, const std::string& url) {
    return app && app->config.mini_mode && (!slot || !slot->force_webkit) && (starts_with(url, "http://") || starts_with(url, "https://"));
}

static gboolean delayed_ram_refresh(gpointer d) { update_ram_button(static_cast<BrowserApp*>(d)); return G_SOURCE_REMOVE; }

static void maybe_teardown_webkit(BrowserApp* app) {
    if (!app) return;
    for (TabSlot* s : app->tabs) if (s->web_view) return;
    free_content_filters(app->filters);
    if (app->web_context) { webkit_web_context_clear_cache(app->web_context); g_object_unref(app->web_context); app->web_context = nullptr; }
    if (app->incognito_context) { g_object_unref(app->incognito_context); app->incognito_context = nullptr; }
#if defined(__GLIBC__)
    malloc_trim(0);
#endif
    g_timeout_add(600, delayed_ram_refresh, app);
}

void update_tab_label(TabSlot* slot) {
    if (!slot || !slot->tab_label) return;
    std::string prefix;
    if ((slot->web_view || slot->mini_view) && slot->loading) prefix += "↻ ";
    if (slot->muted) prefix += "🔇 ";
    else if (slot->playing_audio) prefix += "🔊 ";
    if (slot->incognito) prefix += "[INC] ";
    gtk_label_set_text(GTK_LABEL(slot->tab_label), (prefix + (slot->title.empty() ? "New Tab" : slot->title)).c_str());
}

static void sleep_tab(TabSlot* slot) {
    if (!slot || slot->playing_audio) return;
    if (slot->web_view) {
        if (slot->app && slot->app->web_context) webkit_web_context_clear_cache(slot->app->web_context);
        gtk_widget_destroy(GTK_WIDGET(slot->web_view)); slot->web_view = nullptr;
    }
    if (slot->mini_view) { mini_view_destroy(slot->mini_view); slot->mini_view = nullptr; }
    update_tab_label(slot);
    maybe_teardown_webkit(slot->app);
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
        else gtk_style_context_remove_class(sc, "tab-incognito");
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
    return s ? s->web_view : nullptr;
}

void select_tab_slot(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot) return;
    for (TabSlot* s : app->tabs) if (s != slot) sleep_tab(s);
    if (!slot->web_view && !slot->mini_view) wake_tab(slot, nullptr);
    gint p = gtk_notebook_page_num(GTK_NOTEBOOK(app->notebook), slot->container);
    if (p >= 0) gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), p);
    refresh_tab_strip_active(app);
    update_ram_button(app);
}

void sync_toolbar_for_tab(BrowserApp* app, TabSlot* slot) {
    if (!slot) return;
    if (!slot->web_view && !slot->mini_view && slot == get_current_tab(app)) wake_tab(slot, nullptr);
    std::string shown_url = slot->url, shown_title = slot->title.empty() ? "New Tab" : slot->title;
    bool can_back = false, can_fwd = false, loading = slot->loading;
    gdouble progress = 0.0;

    if (slot->mini_view) {
        shown_url = slot->mini_view->current_url.empty() ? slot->url : slot->mini_view->current_url;
        shown_title = slot->mini_view->current_title.empty() ? "New Tab" : slot->mini_view->current_title;
        can_back = mini_view_can_go_back(slot->mini_view); can_fwd = mini_view_can_go_forward(slot->mini_view);
        loading = slot->mini_view->loading;
    } else if (slot->web_view) {
        const gchar* u = webkit_web_view_get_uri(slot->web_view); if (u && *u) shown_url = u;
        const gchar* t = webkit_web_view_get_title(slot->web_view); if (t && *t) shown_title = t;
        can_back = webkit_web_view_can_go_back(slot->web_view);
        can_fwd = webkit_web_view_can_go_forward(slot->web_view);
        loading = webkit_web_view_is_loading(slot->web_view);
        progress = webkit_web_view_get_estimated_load_progress(slot->web_view);
    }

    gtk_entry_set_text(GTK_ENTRY(app->url_entry), shown_url.c_str());
    std::string suf = slot->incognito ? " - Sasy-Browser (Incognito)" : " - Sasy-Browser";
    gtk_window_set_title(GTK_WINDOW(app->window), (shown_title + suf).c_str());
    gtk_widget_set_sensitive(app->back_btn, can_back);
    gtk_widget_set_sensitive(app->forward_btn, can_fwd);
    gtk_button_set_label(GTK_BUTTON(app->reload_btn), loading ? "✕" : "↻");
    update_star_button(app);
    update_mini_button(app);
    if (app->inc_btn) {
        gtk_button_set_label(GTK_BUTTON(app->inc_btn), slot->incognito ? "INC:ON" : "INC");
        GtkStyleContext* isc = gtk_widget_get_style_context(app->inc_btn);
        if (slot->incognito) gtk_style_context_add_class(isc, "inc-on");
        else gtk_style_context_remove_class(isc, "inc-on");
    }
    refresh_tab_strip_active(app);

    if (loading && progress < 1.0) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), progress);
        gtk_widget_show(app->progress_bar);
    } else {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), 0.0);
        gtk_widget_hide(app->progress_bar);
    }
}

void navigate_current(BrowserApp* app, const std::string& raw_input) {
    TabSlot* slot = get_current_tab(app); if (!slot) return;
    std::string target = normalize_url(raw_input, app->config);
    slot->url = target; slot->reader_active = false;
    bool want_mini = should_use_mini(app, slot, target);
    if (want_mini && slot->mini_view) { mini_view_load_uri(slot->mini_view, target, true); }
    else if (!want_mini && slot->web_view) { apply_tab_policies(app, slot->web_view, target); webkit_web_view_load_uri(slot->web_view, target.c_str()); gtk_widget_grab_focus(GTK_WIDGET(slot->web_view)); }
    else { if (slot->web_view) { gtk_widget_destroy(GTK_WIDGET(slot->web_view)); slot->web_view = nullptr; } if (slot->mini_view) { mini_view_destroy(slot->mini_view); slot->mini_view = nullptr; } wake_tab(slot, nullptr); }
    sync_toolbar_for_tab(app, slot); save_session_state(app);
}

void close_tab_slot(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot) return;
    if (app->config.zero_cookies) clear_browser_cookies(app);
    if (app->tabs.size() <= 1) { navigate_current(app, app->config.home_url); update_ram_button(app); return; }
    if (slot->tab_pill) { gtk_widget_destroy(slot->tab_pill); slot->tab_pill = nullptr; }
    if (slot->mini_view) { mini_view_destroy(slot->mini_view); slot->mini_view = nullptr; }
    gint p = gtk_notebook_page_num(GTK_NOTEBOOK(app->notebook), slot->container);
    app->tabs.erase(std::remove(app->tabs.begin(), app->tabs.end(), slot), app->tabs.end());
    if (p >= 0) gtk_notebook_remove_page(GTK_NOTEBOOK(app->notebook), p);
    delete slot;
    if (TabSlot* cur = get_current_tab(app)) { if (!cur->web_view && !cur->mini_view) wake_tab(cur, nullptr); sync_toolbar_for_tab(app, cur); }
    refresh_tab_strip_active(app); save_session_state(app); maybe_teardown_webkit(app); update_ram_button(app);
}

void close_other_tabs(BrowserApp* app, TabSlot* keep) {
    if (!app || !keep) return;
    std::vector<TabSlot*> to_close;
    for (TabSlot* s : app->tabs) if (s != keep) to_close.push_back(s);
    for (TabSlot* s : to_close) close_tab_slot(app, s);
    select_tab_slot(app, keep);
}

void duplicate_tab_slot(BrowserApp* app, TabSlot* slot) {
    if (app && slot) create_tab(app, slot->url.empty() ? app->config.home_url : slot->url, nullptr, slot->incognito);
}

void detach_tab_to_new_window(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot) return;
    std::string bin = "sasy-browser";
    std::string url = slot->url.empty() ? app->config.home_url : slot->url;
    if (slot->incognito) {
        char* argv[] = { const_cast<char*>(bin.c_str()), const_cast<char*>("--incognito"), const_cast<char*>(url.c_str()), nullptr };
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
    refresh_tab_strip_active(app); save_session_state(app);
}

void zoom_current_tab(BrowserApp* app, int delta) {
    app->zoom_pct = (delta == 0) ? 100 : std::clamp(app->zoom_pct + delta, 60, 220);
    TabSlot* s = get_current_tab(app);
    if (s && s->mini_view) { set_site_zoom(app->db, s->url, app->zoom_pct); mini_view_set_zoom(s->mini_view, app->zoom_pct); }
    else if (s && s->web_view) { set_site_zoom(app->db, s->url, app->zoom_pct); webkit_web_view_set_zoom_level(s->web_view, app->zoom_pct / 100.0); }
}

void open_external_current(BrowserApp* app) {
    TabSlot* s = get_current_tab(app);
    if (s && (starts_with(s->url, "http://") || starts_with(s->url, "https://"))) open_externally(s->url, true);
}

void toggle_mini_mode(BrowserApp* app) {
    app->config.mini_mode = !app->config.mini_mode;
    save_config(app->config, app->config_path);
    update_mini_button(app);
    TabSlot* cur = get_current_tab(app);
    for (TabSlot* s : app->tabs) { s->force_webkit = false; if (s != cur) sleep_tab(s); }
    if (cur) {
        if (cur->web_view) { gtk_widget_destroy(GTK_WIDGET(cur->web_view)); cur->web_view = nullptr; }
        if (cur->mini_view) { mini_view_destroy(cur->mini_view); cur->mini_view = nullptr; }
        wake_tab(cur, nullptr); sync_toolbar_for_tab(app, cur);
    }
    maybe_teardown_webkit(app); update_ram_button(app);
}


WebKitWebContext* ensure_web_context(BrowserApp* app, bool incognito) {
    WebKitWebContext*& ctx_ref = incognito ? app->incognito_context : app->web_context;
    if (ctx_ref) return ctx_ref;

    WebKitMemoryPressureSettings* mps = webkit_memory_pressure_settings_new();
    webkit_memory_pressure_settings_set_memory_limit(mps, 96);
    webkit_memory_pressure_settings_set_strict_threshold(mps, 0.70);
    webkit_memory_pressure_settings_set_conservative_threshold(mps, 0.50);
    webkit_memory_pressure_settings_set_poll_interval(mps, 2.0);
    webkit_memory_pressure_settings_set_kill_threshold(mps, 0.0);
    if (!incognito) webkit_website_data_manager_set_memory_pressure_settings(mps);

    ctx_ref = (incognito || app->config.zero_cookies)
        ? webkit_web_context_new_ephemeral()
        : WEBKIT_WEB_CONTEXT(g_object_new(WEBKIT_TYPE_WEB_CONTEXT, "memory-pressure-settings", mps, nullptr));
    webkit_memory_pressure_settings_free(mps);

    webkit_web_context_set_cache_model(ctx_ref, WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
    webkit_web_context_set_spell_checking_enabled(ctx_ref, FALSE);
    if (WebKitCookieManager* cm = webkit_web_context_get_cookie_manager(ctx_ref)) {
        if (app->config.zero_cookies)
            webkit_cookie_manager_set_persistent_storage(cm, nullptr, WEBKIT_COOKIE_PERSISTENT_STORAGE_TEXT);
        webkit_cookie_manager_set_accept_policy(cm, WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
    }
    webkit_web_context_register_uri_scheme(ctx_ref, "info", on_mybrowser_scheme, app, nullptr);
    g_signal_connect(ctx_ref, "download-started", G_CALLBACK(on_download_started), app);

    WebKitSecurityManager* sec = webkit_web_context_get_security_manager(ctx_ref);
    webkit_security_manager_register_uri_scheme_as_secure(sec, "info");
    webkit_security_manager_register_uri_scheme_as_local(sec, "info");
    if (!incognito) init_content_filters(app->filters, [app]() { apply_policies_all_tabs(app); });
    return ctx_ref;
}

void wake_tab(TabSlot* slot, WebKitWebView* related_view) {
    if (!slot || !slot->app) return;
    BrowserApp* app = slot->app;
    std::string target = normalize_url(slot->url.empty() ? app->config.home_url : slot->url, app->config);
    if (!related_view && !slot->url.empty()) slot->url = target;

    if (!related_view && should_use_mini(app, slot, target)) {
        if (slot->web_view) { gtk_widget_destroy(GTK_WIDGET(slot->web_view)); slot->web_view = nullptr; }
        slot->mini_view = mini_view_create(is_light_theme(app->config), app->config.block_images, get_site_zoom(app->db, target, 100));
        slot->mini_view->on_navigated = [slot](const std::string& u, const std::string& t) {
            slot->url = u; slot->title = t; update_tab_label(slot);
            if (slot == get_current_tab(slot->app)) sync_toolbar_for_tab(slot->app, slot);
            save_session_state(slot->app);
        };
        slot->mini_view->on_loading = [slot](bool ld) {
            slot->loading = ld; update_tab_label(slot);
            if (slot == get_current_tab(slot->app)) sync_toolbar_for_tab(slot->app, slot);
            if (!ld) update_ram_button(slot->app);
        };
        slot->mini_view->on_open_webkit = [slot](const std::string& u) {
            slot->force_webkit = true; slot->url = u;
            if (slot->mini_view) { mini_view_destroy(slot->mini_view); slot->mini_view = nullptr; }
            wake_tab(slot, nullptr); sync_toolbar_for_tab(slot->app, slot);
        };
        slot->mini_view->on_open_new_tab = [app, slot](const std::string& u) { create_tab(app, u, nullptr, slot->incognito); };
        slot->mini_view->on_download = [app](const std::string& u) { start_download(app->downloads, u); update_dl_button(app); };
        gtk_box_pack_start(GTK_BOX(slot->container), slot->mini_view->outer_box, TRUE, TRUE, 0);
        gtk_widget_show_all(slot->mini_view->outer_box);
        mini_view_load_uri(slot->mini_view, target, true);
        maybe_teardown_webkit(app); return;
    }

    if (slot->mini_view) { mini_view_destroy(slot->mini_view); slot->mini_view = nullptr; }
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

    slot->web_view = WEBKIT_WEB_VIEW(w);
    if (ucm) {
        g_signal_connect(ucm, "script-message-received::sasy", G_CALLBACK(on_script_message), slot);
        g_signal_connect(ucm, "script-message-received::sasyext", G_CALLBACK(on_ext_script_message), slot);
        g_object_unref(ucm);
    }
    apply_webview_background(app, slot->web_view);
    apply_domain_zoom(app, slot, target);

    WebKitSettings* st = webkit_web_view_get_settings(slot->web_view);
    webkit_settings_set_enable_page_cache(st, FALSE);
    webkit_settings_set_enable_webgl(st, FALSE);
    webkit_settings_set_enable_smooth_scrolling(st, FALSE);
    webkit_settings_set_enable_media_stream(st, FALSE);
    webkit_settings_set_enable_webrtc(st, FALSE);
    webkit_settings_set_hardware_acceleration_policy(st, WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);
    apply_tab_policies(app, slot->web_view, target);

    g_signal_connect(slot->web_view, "notify::uri", G_CALLBACK(on_uri_changed), slot);
    g_signal_connect(slot->web_view, "notify::title", G_CALLBACK(on_title_changed), slot);
    g_signal_connect(slot->web_view, "notify::is-playing-audio", G_CALLBACK(on_audio_changed), slot);
    g_signal_connect(slot->web_view, "notify::estimated-load-progress", G_CALLBACK(on_progress_changed), slot);
    g_signal_connect(slot->web_view, "load-changed", G_CALLBACK(on_load_changed), slot);
    g_signal_connect(slot->web_view, "load-failed", G_CALLBACK(on_load_failed), slot);
    g_signal_connect(slot->web_view, "load-failed-with-tls-errors", G_CALLBACK(on_load_failed_tls), slot);
    g_signal_connect(slot->web_view, "web-process-terminated", G_CALLBACK(on_web_process_crashed), slot);
    g_signal_connect(slot->web_view, "permission-request", G_CALLBACK(on_permission_request), slot);
    g_signal_connect(slot->web_view, "create", G_CALLBACK(on_create_webview), slot);
    g_signal_connect(slot->web_view, "context-menu", G_CALLBACK(on_webview_context_menu), slot);

    gtk_box_pack_start(GTK_BOX(slot->container), w, TRUE, TRUE, 0);
    gtk_widget_show(w);
    update_tab_label(slot);
    if (!related_view && !slot->url.empty()) webkit_web_view_load_uri(slot->web_view, target.c_str());
}

static TabSlot* make_tab_shell(BrowserApp* app, const std::string& url, const std::string& title, bool incognito) {
    auto* slot = new TabSlot();
    slot->app = app; slot->url = url; slot->title = title.empty() ? "New Tab" : title; slot->incognito = incognito;
    slot->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_object_set_data(G_OBJECT(slot->container), "tab-slot", slot);

    slot->tab_pill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(slot->tab_pill), "tab-pill");

    GtkWidget* sel_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(sel_btn), GTK_RELIEF_NONE);
    slot->tab_label = gtk_label_new(slot->title.c_str());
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
    update_tab_label(slot);
    return slot;
}

TabSlot* create_tab(BrowserApp* app, const std::string& url, WebKitWebView* related_view, bool incognito) {
    TabSlot* slot = make_tab_shell(app, url, "New Tab", incognito);
    if (!related_view) for (TabSlot* s : app->tabs) if (s != slot) sleep_tab(s);
    wake_tab(slot, related_view);
    gint page = gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), slot->container, nullptr);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), page);
    sync_toolbar_for_tab(app, slot);
    save_session_state(app);
    update_ram_button(app);
    return slot;
}

void save_session_state(BrowserApp* app) {
    if (!app || !app->config.restore_session || !app->db.handle) return;
    std::vector<SavedTab> list;
    for (size_t i = 0; i < app->tabs.size(); ++i) {
        TabSlot* s = app->tabs[i];
        if (s->incognito) continue;
        list.push_back({static_cast<int>(i), s->url.empty() ? app->config.home_url : s->url,
                        s->title.empty() ? "New Tab" : s->title, false, app->config.mini_mode});
    }
    save_current_session(app->db, list);
}

void restore_session_state(BrowserApp* app) {
    if (!app || !app->config.restore_session || !app->db.handle) return;
    auto saved = load_saved_session(app->db);
    if (saved.empty()) return;
    for (size_t i = 0; i < saved.size(); ++i) {
        TabSlot* slot = make_tab_shell(app, saved[i].url, saved[i].title, false);
        gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), slot->container, nullptr);
    }
    if (!app->tabs.empty()) select_tab_slot(app, app->tabs[0]);
}

void cleanup_browser_app(BrowserApp* app) {
    if (app->ram_timer_id) { g_source_remove(app->ram_timer_id); app->ram_timer_id = 0; }
    save_session_state(app);
    free_download_manager(app->downloads);
    for (TabSlot* s : app->tabs) { if (s->mini_view) mini_view_destroy(s->mini_view); delete s; }
    app->tabs.clear();
    free_content_filters(app->filters);
    if (app->web_context) { g_object_unref(app->web_context); app->web_context = nullptr; }
    if (app->incognito_context) { g_object_unref(app->incognito_context); app->incognito_context = nullptr; }
    db_close(app->db);
}

void trigger_element_zapper(BrowserApp* app) {
    if (!app) return;
    WebKitWebView* view = get_current_webview(app);
    if (!view) return;
    const gchar* uri = webkit_web_view_get_uri(view);
    if (!uri || (!starts_with(uri, "http://") && !starts_with(uri, "https://"))) return;
    static const char* kZapJs =
        "(function(){if(window.__sasyZapOn){window.__sasyStopZap();return;}window.__sasyZapOn=true;"
        "var ov=document.createElement('div');ov.style.cssText='position:fixed;pointer-events:none;z-index:2147483646;border:2px dashed #ff4d4f;background:rgba(255,77,79,0.16);border-radius:4px;display:none;';"
        "var tip=document.createElement('div');tip.textContent='ZAP MODE: Click element to hide (ESC to cancel)';"
        "tip.style.cssText='position:fixed;top:12px;left:50%;transform:translateX(-50%);z-index:2147483647;background:#16161a;color:#f1f3f4;border:1px solid #ff4d4f;padding:7px 14px;border-radius:999px;font:600 12px sans-serif;pointer-events:none;box-shadow:0 6px 20px rgba(0,0,0,0.45);';"
        "document.documentElement.appendChild(ov);document.documentElement.appendChild(tip);"
        "function esc(s){return(window.CSS&&CSS.escape)?CSS.escape(s):s.replace(/[^a-zA-Z0-9_-]/g,'\\\\$&');}"
        "function sel(el){if(el.id&&document.querySelectorAll('#'+esc(el.id)).length===1)return'#'+esc(el.id);"
        "var p=[],c=el;while(c&&c.nodeType===1&&c!==document.documentElement&&p.length<4){var t=c.tagName.toLowerCase();"
        "if(c.id&&document.querySelectorAll('#'+esc(c.id)).length===1){p.unshift('#'+esc(c.id));break;}"
        "var cl=Array.from(c.classList||[]).filter(function(x){return x&&!/^(active|hover|focus|selected|open)$/i.test(x)&&x.length<40;}).slice(0,2);"
        "var part=t+(cl.length?'.'+cl.map(esc).join('.'):'');"
        "var sb=c.parentElement?Array.from(c.parentElement.children).filter(function(x){return x.tagName===c.tagName;}):[];"
        "if(sb.length>1)part+=':nth-of-type('+(sb.indexOf(c)+1)+')';p.unshift(part);"
        "if(document.querySelectorAll(p.join(' > ')).length===1)break;c=c.parentElement;}return p.join(' > ');}"
        "var cur=null;function mv(e){var el=document.elementFromPoint(e.clientX,e.clientY);"
        "if(!el||el===ov||el===tip||el===document.body||el===document.documentElement){ov.style.display='none';cur=null;return;}"
        "cur=el;var r=el.getBoundingClientRect();ov.style.left=r.left+'px';ov.style.top=r.top+'px';ov.style.width=r.width+'px';ov.style.height=r.height+'px';ov.style.display='block';}"
        "function stop(){window.__sasyZapOn=false;document.removeEventListener('mousemove',mv,true);document.removeEventListener('click',ck,true);document.removeEventListener('keydown',kd,true);"
        "if(ov.parentNode)ov.parentNode.removeChild(ov);if(tip.parentNode)tip.parentNode.removeChild(tip);}"
        "window.__sasyStopZap=stop;function kd(e){if(e.key==='Escape'){e.preventDefault();e.stopPropagation();stop();}}"
        "function ck(e){e.preventDefault();e.stopPropagation();var tg=cur||document.elementFromPoint(e.clientX,e.clientY);"
        "if(!tg||tg===document.body||tg===document.documentElement){stop();return;}var s=sel(tg);tg.style.setProperty('display','none','important');stop();"
        "if(s){window.webkit.messageHandlers.sasy.postMessage('action=zap_add&domain='+encodeURIComponent(location.hostname)+'&selector='+encodeURIComponent(s));var ut=document.createElement('div');ut.style.cssText='position:fixed;bottom:20px;right:20px;z-index:2147483647;background:#16161a;color:#f1f3f4;border:1px solid #2e2e36;padding:10px 14px;border-radius:999px;font:600 13px sans-serif;display:flex;gap:10px;align-items:center;box-shadow:0 6px 20px rgba(0,0,0,0.45);';var ub=document.createElement('button');ub.textContent='Undo';ub.style.cssText='background:#8ab4f8;color:#0b0b0d;border:none;border-radius:999px;padding:4px 12px;font-weight:700;cursor:pointer;';ub.onclick=function(){tg.style.display='';window.webkit.messageHandlers.sasy.postMessage('action=zap_remove&domain='+encodeURIComponent(location.hostname)+'&selector='+encodeURIComponent(s));if(ut.parentNode)ut.parentNode.removeChild(ut);};ut.textContent='Element zapped ';ut.appendChild(ub);document.documentElement.appendChild(ut);setTimeout(function(){if(ut.parentNode)ut.parentNode.removeChild(ut);},4500);}}"
        "document.addEventListener('mousemove',mv,true);document.addEventListener('click',ck,true);document.addEventListener('keydown',kd,true);})();";
    webkit_web_view_evaluate_javascript(view, kZapJs, -1, nullptr, nullptr, nullptr, nullptr, nullptr);
}
