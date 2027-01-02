#include "json.hpp"
#include <libsoup/soup.h>
#include <cstdio>
#include "browser.hpp"
#include "utils.hpp"

#include <gdk/gdkkeysyms.h>

static GtkWidget* make_icon_btn(const char* label, const char* tip) {
    GtkWidget* b = gtk_button_new_with_label(label);
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "icon-btn");
    if (tip) gtk_widget_set_tooltip_text(b, tip);
    return b;
}

static gboolean on_tab_strip_scroll(GtkWidget* widget, GdkEventScroll* ev, gpointer) {
    GtkAdjustment* adj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(widget));
    if (!adj) return FALSE;
    double delta = 0.0;
    if (ev->direction == GDK_SCROLL_UP || ev->direction == GDK_SCROLL_LEFT) delta = -48.0;
    else if (ev->direction == GDK_SCROLL_DOWN || ev->direction == GDK_SCROLL_RIGHT) delta = 48.0;
    else if (ev->direction == GDK_SCROLL_SMOOTH) delta = (ev->delta_y + ev->delta_x) * 32.0;
    if (delta != 0.0) { gtk_adjustment_set_value(adj, gtk_adjustment_get_value(adj) + delta); return TRUE; }
    return FALSE;
}

void find_in_current_tab(BrowserApp* app, bool forward) {
    if (!app || !app->find_entry) return;
    const gchar* raw = gtk_entry_get_text(GTK_ENTRY(app->find_entry));
    std::string q = trim(raw ? raw : "");
    TabSlot* s = get_current_tab(app);
    if (!s) return;
    if (s->mini_view) { if (q.empty()) { mini_view_clear_find(s->mini_view); gtk_label_set_text(GTK_LABEL(app->find_label), ""); } else { mini_view_find(s->mini_view, q, forward); gtk_label_set_text(GTK_LABEL(app->find_label), "Active"); } return; }
    if (!s->web_view) return;
    WebKitFindController* fc = webkit_web_view_get_find_controller(s->web_view);
    if (q.empty()) { webkit_find_controller_search_finish(fc); gtk_label_set_text(GTK_LABEL(app->find_label), ""); return; }
    const gchar* cur = webkit_find_controller_get_search_text(fc);
    if (!cur || q != cur) {
        webkit_find_controller_search(fc, q.c_str(),
            WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND, 500);
        gtk_label_set_text(GTK_LABEL(app->find_label), "Active");
    } else if (forward) webkit_find_controller_search_next(fc);
    else webkit_find_controller_search_previous(fc);
}

void toggle_find_bar(BrowserApp* app) {
    if (!app || !app->find_bar) return;
    gtk_widget_set_no_show_all(app->find_bar, FALSE); gtk_widget_show_all(app->find_bar);
    gtk_widget_grab_focus(app->find_entry);
    gtk_editable_select_region(GTK_EDITABLE(app->find_entry), 0, -1);
}

void close_find_bar(BrowserApp* app) {
    if (!app || !app->find_bar) return;
    if (TabSlot* s = get_current_tab(app)) if (s->mini_view) mini_view_clear_find(s->mini_view);
    if (WebKitWebView* v = get_current_webview(app))
        webkit_find_controller_search_finish(webkit_web_view_get_find_controller(v));
    gtk_label_set_text(GTK_LABEL(app->find_label), "");
    gtk_widget_hide(app->find_bar);
}

struct ProfilePickData { BrowserApp* app = nullptr; LoginCredential cred; };

static void on_save_login_clicked(GtkButton*, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    std::string m = a->config.pin_hash.empty() ? "default_master_key" : a->config.pin_hash;
    save_login(a->db, m, a->pending_save_origin, a->pending_save_user, a->pending_save_pass);
    hide_login_prompt(a);
    if (WebKitWebView* v = get_current_webview(a)) show_js_toast(v, "Password saved securely!");
}
static void on_hide_login_clicked(GtkButton*, gpointer d) { hide_login_prompt(static_cast<BrowserApp*>(d)); }
static void on_profile_picked(GtkButton*, gpointer d) {
    auto* p = static_cast<ProfilePickData*>(d);
    BrowserApp* a = p->app;
    std::string u = p->cred.username, pass = p->cred.password;
    delete p;
    if (WebKitWebView* v = get_current_webview(a)) {
        std::string js = "(function(){var u=\"" + json_escape(u) + "\",p=\"" + json_escape(pass) + "\";"
            "var pws=document.querySelectorAll('input[type=\"password\"]');pws.forEach(function(x){x.value=p;x.dispatchEvent(new Event('input',{bubbles:true}));});"
            "var us=document.querySelectorAll('input[type=\"email\"],input[name*=\"user\" i],input[name*=\"mail\" i],input[name*=\"login\" i],input[autocomplete=\"username\"]');"
            "if(us.length){us[0].value=u;us[0].dispatchEvent(new Event('input',{bubbles:true}));}})();";
        webkit_web_view_evaluate_javascript(v, js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
    }
    hide_login_prompt(a);
}

void hide_login_prompt(BrowserApp* app) {
    if (!app || !app->login_bar) return;
    gtk_widget_hide(app->login_bar);
    app->pending_save_origin.clear(); app->pending_save_user.clear(); app->pending_save_pass.clear();
}

void show_save_login_prompt(BrowserApp* app, const std::string& origin, const std::string& user, const std::string& pass) {
    if (!app || !app->login_bar) return;
    app->pending_save_origin = origin; app->pending_save_user = user; app->pending_save_pass = pass;
    gtk_label_set_text(GTK_LABEL(app->login_label), ("Save password for " + origin + "? (" + user + ")").c_str());
    GList* ch = gtk_container_get_children(GTK_CONTAINER(app->login_box_actions));
    for (GList* l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    GtkWidget* save_btn = gtk_button_new_with_label("Save");
    gtk_style_context_add_class(gtk_widget_get_style_context(save_btn), "accent-btn");
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_login_clicked), app);
    GtkWidget* close_btn = make_icon_btn("✕", "Dismiss");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_hide_login_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->login_box_actions), save_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->login_box_actions), close_btn, FALSE, FALSE, 0);
    gtk_widget_set_no_show_all(app->login_bar, FALSE); gtk_widget_show_all(app->login_bar);
}

void show_choose_profile_prompt(BrowserApp* app, const std::string& origin, const std::vector<LoginCredential>& logins) {
    if (!app || !app->login_bar || logins.empty()) return;
    gtk_label_set_text(GTK_LABEL(app->login_label), ("Choose account for " + origin + ":").c_str());
    GList* ch = gtk_container_get_children(GTK_CONTAINER(app->login_box_actions));
    for (GList* l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);
    for (const auto& log : logins) {
        GtkWidget* ub = gtk_button_new_with_label(log.username.c_str());
        gtk_style_context_add_class(gtk_widget_get_style_context(ub), "accent-btn");
        auto* pd = new ProfilePickData{app, log};
        g_signal_connect(ub, "clicked", G_CALLBACK(on_profile_picked), pd);
        gtk_box_pack_start(GTK_BOX(app->login_box_actions), ub, FALSE, FALSE, 0);
    }
    GtkWidget* close_btn = make_icon_btn("✕", "Dismiss");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_hide_login_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->login_box_actions), close_btn, FALSE, FALSE, 0);
    gtk_widget_set_no_show_all(app->login_bar, FALSE); gtk_widget_show_all(app->login_bar);
}

static void on_palette_action_clicked(GtkButton*, gpointer p) {
    auto* fn = static_cast<std::function<void()>*>(p);
    if (fn) { (*fn)(); delete fn; }
}

void close_command_palette(BrowserApp* app) {
    if (app && app->cmd_palette) gtk_widget_hide(app->cmd_palette);
}

static void on_cmd_entry_changed(GtkEntry* entry, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    const gchar* raw = gtk_entry_get_text(entry);
    std::string q = to_lower(trim(raw ? raw : ""));
    GList* ch = gtk_container_get_children(GTK_CONTAINER(app->cmd_list));
    for (GList* l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    struct CmdItem { std::string title; std::string desc; std::function<void()> action; };
    std::vector<CmdItem> items = {
        {"New Tab", "Open Bing Home", [app](){ close_command_palette(app); create_tab(app, app->config.home_url); }},
        {"New Incognito Tab", "Private browsing", [app](){ close_command_palette(app); create_tab(app, app->config.home_url, nullptr, true); }},
        {"Toggle Mini Mode", "Lightweight WebKit mode", [app](){ close_command_palette(app); toggle_mini_mode(app); }},
        {"Toggle Reader View", "Clean article view", [app](){ close_command_palette(app); if (TabSlot* s = get_current_tab(app)) toggle_reader_mode_view(app, s); }},
        {"Settings", "Search engine & theme", [app](){ close_command_palette(app); toggle_settings_drawer(app); }},
        {"Zap Element (Ctrl+E)", "Click to hide page clutter", [app](){ close_command_palette(app); trigger_element_zapper(app); }},
        {"Browser Info", "Open info://sasy.browser/", [app](){ close_command_palette(app); navigate_current(app, "info://sasy.browser/"); }},
        {"Settings Help", "Open info://sasy.browser/helps", [app](){ close_command_palette(app); navigate_current(app, "info://sasy.browser/helps"); }},
        {"Zapper Settings", "Open info://sasy.browser/zapper.settings", [app](){ close_command_palette(app); navigate_current(app, "info://sasy.browser/zapper.settings"); }},
        {"Adblock Settings", "Open info://sasy.browser/adblock.settings", [app](){ close_command_palette(app); navigate_current(app, "info://sasy.browser/adblock.settings"); }},
    };
    for (const auto& b : app->user_data.bookmarks) {
        items.push_back({"★ " + b.title, b.url, [app, b](){ close_command_palette(app); navigate_current(app, b.url); }});
    }
    for (TabSlot* s : app->tabs) {
        items.push_back({"Switch to Tab: " + s->title, s->url, [app, s](){ close_command_palette(app); select_tab_slot(app, s); }});
    }

    int matches = 0;
    for (const auto& it : items) {
        if (!q.empty() && to_lower(it.title).find(q) == std::string::npos && to_lower(it.desc).find(q) == std::string::npos) continue;
        GtkWidget* rb = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(rb), GTK_RELIEF_NONE);
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget* l1 = gtk_label_new(it.title.c_str()); gtk_label_set_xalign(GTK_LABEL(l1), 0.0f);
        GtkWidget* l2 = gtk_label_new(it.desc.c_str());
        gtk_box_pack_start(GTK_BOX(box), l1, FALSE, FALSE, 4);
        gtk_box_pack_end(GTK_BOX(box), l2, FALSE, FALSE, 4);
        gtk_container_add(GTK_CONTAINER(rb), box);
        g_signal_connect(rb, "clicked", G_CALLBACK(on_palette_action_clicked), new std::function<void()>(it.action));
        gtk_box_pack_start(GTK_BOX(app->cmd_list), rb, FALSE, FALSE, 1);
        if (++matches >= 8) break;
    }
    gtk_widget_show_all(app->cmd_list);
}

void toggle_command_palette(BrowserApp* app) {
    if (!app || !app->cmd_palette) return;
    if (gtk_widget_get_visible(app->cmd_palette)) { close_command_palette(app); return; }
    gtk_entry_set_text(GTK_ENTRY(app->cmd_entry), "");
    on_cmd_entry_changed(GTK_ENTRY(app->cmd_entry), app);
    gtk_widget_set_no_show_all(app->cmd_palette, FALSE); gtk_widget_show_all(app->cmd_palette);
    gtk_widget_grab_focus(app->cmd_entry);
}

void toggle_settings_drawer(BrowserApp* app) {
    if (!app || !app->settings_drawer) return;
    if (gtk_widget_get_visible(app->settings_drawer)) { gtk_widget_hide(app->settings_drawer); gtk_widget_set_no_show_all(app->settings_drawer, TRUE); }
    else {
        if (auto* w = g_object_get_data(G_OBJECT(app->settings_drawer), "cook-chk")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), app->config.zero_cookies);
        if (auto* w = g_object_get_data(G_OBJECT(app->settings_drawer), "mini-chk")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), app->config.mini_mode);
        if (auto* w = g_object_get_data(G_OBJECT(app->settings_drawer), "js-chk")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), app->config.disable_js);
        if (auto* w = g_object_get_data(G_OBJECT(app->settings_drawer), "img-chk")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), app->config.block_images);
        if (auto* w = g_object_get_data(G_OBJECT(app->settings_drawer), "adb-chk")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), app->config.adblock_enabled);
        if (auto* w = g_object_get_data(G_OBJECT(app->settings_drawer), "rdr-chk")) { TabSlot* s = get_current_tab(app); gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), s && s->reader_active); }
        if (auto* w = g_object_get_data(G_OBJECT(app->settings_drawer), "upd-chk")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), app->config.check_updates);
        gtk_widget_set_no_show_all(app->settings_drawer, FALSE); gtk_widget_show_all(app->settings_drawer);
    }
}

static void on_settings_changed(GtkComboBox*, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    if (!app->settings_engine_combo || !app->settings_theme_combo) return;

    const char* engines[] = { "bing", "duckduckgo", "google", "brave", "startpage", "ecosia" };
    const char* homes[] = { "https://www.bing.com", "https://duckduckgo.com", "https://www.google.com", "https://search.brave.com", "https://www.startpage.com", "https://www.ecosia.org" };
    int ei = gtk_combo_box_get_active(GTK_COMBO_BOX(app->settings_engine_combo));
    std::string old_e = app->config.search_engine;
    if (ei >= 0 && ei < 6) { app->config.search_engine = engines[ei]; app->config.home_url = homes[ei]; }
    bool eng_changed = (old_e != app->config.search_engine);

    int ti = gtk_combo_box_get_active(GTK_COMBO_BOX(app->settings_theme_combo));
    bool old_light = is_light_theme(app->config);
    app->config.theme = (ti == 1) ? "white" : "black";

    save_config(app->config, app->config_path);
    apply_gtk_theme(app);

    if (eng_changed) navigate_current(app, app->config.home_url);
    else if (old_light != is_light_theme(app->config)) {
        if (WebKitWebView* v = get_current_webview(app)) webkit_web_view_reload(v);
    }
}

static void on_switch_page(GtkNotebook*, GtkWidget* page, guint, gpointer d) {
    auto* app = static_cast<BrowserApp*>(d);
    if (!page) return;
    if (auto* slot = static_cast<TabSlot*>(g_object_get_data(G_OBJECT(page), "tab-slot")))
        sync_toolbar_for_tab(app, slot);
}
static void on_back_clicked(GtkButton*, gpointer d) { if (TabSlot* s = get_current_tab(static_cast<BrowserApp*>(d))) { if (s->mini_view) mini_view_go_back(s->mini_view); else if (s->web_view) webkit_web_view_go_back(s->web_view); } }
static void on_forward_clicked(GtkButton*, gpointer d) { if (TabSlot* s = get_current_tab(static_cast<BrowserApp*>(d))) { if (s->mini_view) mini_view_go_forward(s->mini_view); else if (s->web_view) webkit_web_view_go_forward(s->web_view); } }
static void on_reload_clicked(GtkButton*, gpointer d) { if (TabSlot* s = get_current_tab(static_cast<BrowserApp*>(d))) { if (s->mini_view) { if (s->mini_view->loading) mini_view_stop(s->mini_view); else mini_view_reload(s->mini_view); } else if (s->web_view) { if (webkit_web_view_is_loading(s->web_view)) webkit_web_view_stop_loading(s->web_view); else webkit_web_view_reload(s->web_view); } } }
static void on_home_clicked(GtkButton*, gpointer d) { auto* a = static_cast<BrowserApp*>(d); navigate_current(a, a->config.home_url); }
struct PopNavData { BrowserApp* app; std::string url; };
static void on_pop_nav_clicked(GtkButton*, gpointer p) {
    auto* d = static_cast<PopNavData*>(p);
    navigate_current(d->app, d->url);
    GtkWidget* cp = GTK_WIDGET(g_object_get_data(G_OBJECT(d->app->star_btn), "cur-pop"));
    if (cp) gtk_widget_destroy(cp);
    delete d;
}
static void on_pop_del_clicked(GtkButton*, gpointer p) {
    auto* d = static_cast<PopNavData*>(p);
    remove_bookmark(d->app->user_data, d->url);
    update_star_button(d->app);
    GtkWidget* cp = GTK_WIDGET(g_object_get_data(G_OBJECT(d->app->star_btn), "cur-pop"));
    if (cp) gtk_widget_destroy(cp);
    delete d;
}
static void on_pop_open_dl(GtkButton*, gpointer p) {
    auto* path = static_cast<std::string*>(p);
    open_externally(*path, false);
    delete path;
}
static void show_favorites_popover(BrowserApp* app) {
    GtkWidget* pop = gtk_popover_new(app->star_btn);
    gtk_popover_set_position(GTK_POPOVER(pop), GTK_POS_BOTTOM);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_widget_set_size_request(box, 320, -1);
    TabSlot* s = get_current_tab(app);
    std::string cur_url = s ? s->url : "";
    std::string cur_title = s ? s->title : "New Tab";
    bool is_bm = is_bookmarked(app->user_data, cur_url);
    GtkWidget* toggle_btn = gtk_button_new_with_label(is_bm ? "★ Remove current page from Favorites" : "☆ Add current page to Favorites");
    gtk_style_context_add_class(gtk_widget_get_style_context(toggle_btn), is_bm ? "drawer-btn" : "accent-btn");
    g_signal_connect(toggle_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){
        auto* a = static_cast<BrowserApp*>(d);
        TabSlot* ts = get_current_tab(a);
        if (ts) { toggle_bookmark(a->user_data, ts->url, ts->title); update_star_button(a); }
        GtkWidget* cp = GTK_WIDGET(g_object_get_data(G_OBJECT(a->star_btn), "cur-pop"));
        if (cp) gtk_widget_destroy(cp);
    }), app);
    gtk_box_pack_start(GTK_BOX(box), toggle_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);
    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(scroll, -1, 250);
    GtkWidget* list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    if (app->user_data.bookmarks.empty()) {
        GtkWidget* empty_lbl = gtk_label_new("No favorites saved yet.");
        gtk_box_pack_start(GTK_BOX(list_box), empty_lbl, FALSE, FALSE, 8);
    } else {
        for (const auto& b : app->user_data.bookmarks) {
            GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
            GtkWidget* b_btn = gtk_button_new();
            gtk_button_set_relief(GTK_BUTTON(b_btn), GTK_RELIEF_NONE);
            GtkWidget* b_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
            GtkWidget* l_title = gtk_label_new(b.title.c_str());
            gtk_label_set_xalign(GTK_LABEL(l_title), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(l_title), PANGO_ELLIPSIZE_END);
            GtkWidget* l_url = gtk_label_new(b.url.c_str());
            gtk_label_set_xalign(GTK_LABEL(l_url), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(l_url), PANGO_ELLIPSIZE_END);
            gtk_box_pack_start(GTK_BOX(b_box), l_title, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(b_box), l_url, FALSE, FALSE, 0);
            gtk_container_add(GTK_CONTAINER(b_btn), b_box);
            g_signal_connect(b_btn, "clicked", G_CALLBACK(on_pop_nav_clicked), (new PopNavData{app, b.url}));
            GtkWidget* del_btn = gtk_button_new_with_label("×");
            gtk_button_set_relief(GTK_BUTTON(del_btn), GTK_RELIEF_NONE);
            g_signal_connect(del_btn, "clicked", G_CALLBACK(on_pop_del_clicked), (new PopNavData{app, b.url}));
            gtk_box_pack_start(GTK_BOX(row), b_btn, TRUE, TRUE, 0);
            gtk_box_pack_end(GTK_BOX(row), del_btn, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(list_box), row, FALSE, FALSE, 0);
        }
    }
    gtk_container_add(GTK_CONTAINER(scroll), list_box);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(pop), box);
    g_object_set_data(G_OBJECT(app->star_btn), "cur-pop", pop);
    gtk_widget_show_all(pop);
}
struct PopDlCtx { BrowserApp* app; int id; };
static void reopen_dl_pop(BrowserApp* a); 
static void on_dl_open_folder(GtkButton*, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    gchar* fm = g_find_program_in_path("thunar");
    if (!fm) fm = g_find_program_in_path("pcmanfm");
    if (fm) { char* av[] = { fm, const_cast<char*>(a->downloads.download_dir.c_str()), nullptr }; g_spawn_async(nullptr, av, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr); g_free(fm); }
    else open_externally(a->downloads.download_dir, false);
}
static void on_dl_start_clicked(GtkButton*, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    GtkEntry* en = GTK_ENTRY(g_object_get_data(G_OBJECT(a->dl_btn), "dl-entry"));
    if (!en) return;
    std::string u = trim(gtk_entry_get_text(en) ? gtk_entry_get_text(en) : "");
    if (starts_with(u, "http://") || starts_with(u, "https://")) { start_download(a->downloads, u); update_dl_button(a); reopen_dl_pop(a); }
}
static void on_dl_pause_cb(GtkButton*, gpointer p) { auto* c = static_cast<PopDlCtx*>(p); pause_download(c->app->downloads, c->id); update_dl_button(c->app); reopen_dl_pop(c->app); delete c; }
static void on_dl_resume_cb(GtkButton*, gpointer p) { auto* c = static_cast<PopDlCtx*>(p); resume_download(c->app->downloads, c->id); update_dl_button(c->app); reopen_dl_pop(c->app); delete c; }
static void on_dl_del_cb(GtkButton*, gpointer p) { auto* c = static_cast<PopDlCtx*>(p); remove_download(c->app->downloads, c->id); update_dl_button(c->app); reopen_dl_pop(c->app); delete c; }
static void fill_dl_list(BrowserApp* app, GtkWidget* list_box) {
    GList* ch = gtk_container_get_children(GTK_CONTAINER(list_box));
    for (GList* l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);
    if (app->downloads.items.empty()) {
        gtk_box_pack_start(GTK_BOX(list_box), gtk_label_new("No downloads yet."), FALSE, FALSE, 8);
    } else {
        for (const auto* d : app->downloads.items) {
            GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
            GtkWidget* info = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
            GtkWidget* fn = gtk_label_new(d->filename.c_str());
            gtk_label_set_xalign(GTK_LABEL(fn), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(fn), PANGO_ELLIPSIZE_END);
            std::string st_str = download_status_label(d->status) + " · " + format_bytes(d->received_bytes);
            if (d->total_bytes > 0 && d->total_bytes >= d->received_bytes) st_str += " / " + format_bytes(d->total_bytes);
            if (!d->error.empty()) st_str += " (" + d->error + ")";
            GtkWidget* st_lbl = gtk_label_new(st_str.c_str());
            gtk_label_set_xalign(GTK_LABEL(st_lbl), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(st_lbl), PANGO_ELLIPSIZE_END);
            gtk_box_pack_start(GTK_BOX(info), fn, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(info), st_lbl, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(row), info, TRUE, TRUE, 0);
            if (d->status == DownloadStatus::Running) {
                GtkWidget* pb = gtk_button_new_with_label("Pause"); gtk_button_set_relief(GTK_BUTTON(pb), GTK_RELIEF_NONE);
                PopDlCtx* pc = new PopDlCtx{app, d->id}; g_signal_connect(pb, "clicked", G_CALLBACK(on_dl_pause_cb), pc);
                gtk_box_pack_start(GTK_BOX(row), pb, FALSE, FALSE, 0);
            } else if (d->status == DownloadStatus::Paused || d->status == DownloadStatus::Failed || d->status == DownloadStatus::Cancelled) {
                GtkWidget* rb = gtk_button_new_with_label("Resume"); gtk_button_set_relief(GTK_BUTTON(rb), GTK_RELIEF_NONE);
                PopDlCtx* rc = new PopDlCtx{app, d->id}; g_signal_connect(rb, "clicked", G_CALLBACK(on_dl_resume_cb), rc);
                gtk_box_pack_start(GTK_BOX(row), rb, FALSE, FALSE, 0);
            } else if (d->status == DownloadStatus::Done) {
                GtkWidget* ob = gtk_button_new_with_label("Open"); gtk_button_set_relief(GTK_BUTTON(ob), GTK_RELIEF_NONE);
                g_signal_connect(ob, "clicked", G_CALLBACK(on_pop_open_dl), new std::string(d->dest_path));
                gtk_box_pack_start(GTK_BOX(row), ob, FALSE, FALSE, 0);
            }
            GtkWidget* db = gtk_button_new_with_label("×"); gtk_button_set_relief(GTK_BUTTON(db), GTK_RELIEF_NONE);
            PopDlCtx* dc = new PopDlCtx{app, d->id}; g_signal_connect(db, "clicked", G_CALLBACK(on_dl_del_cb), dc);
            gtk_box_pack_start(GTK_BOX(row), db, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(list_box), row, FALSE, FALSE, 0);
        }
    }
    gtk_widget_show_all(list_box);
}
static gboolean on_dl_pop_tick(gpointer data) {
    GtkWidget* pop = GTK_WIDGET(data);
    auto* app = static_cast<BrowserApp*>(g_object_get_data(G_OBJECT(pop), "dl-app"));
    GtkWidget* lb = GTK_WIDGET(g_object_get_data(G_OBJECT(pop), "dl-list"));
    if (!app || !lb) return G_SOURCE_REMOVE;
    std::string sig;
    for (const auto* d : app->downloads.items) sig += std::to_string(d->id) + ":" + std::to_string((int)d->status) + ":" + std::to_string(d->received_bytes) + ":" + d->error + "|";
    const char* old = static_cast<const char*>(g_object_get_data(G_OBJECT(pop), "dl-sig"));
    if (!old || sig != old) { g_object_set_data_full(G_OBJECT(pop), "dl-sig", g_strdup(sig.c_str()), g_free); fill_dl_list(app, lb); }
    return G_SOURCE_CONTINUE;
}
static void on_dl_pop_destroy(GtkWidget* pop, gpointer) {
    guint tid = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(pop), "dl-tid"));
    if (tid) g_source_remove(tid);
}
static void show_downloads_popover(BrowserApp* app) {
    if (GtkWidget* old = GTK_WIDGET(g_object_get_data(G_OBJECT(app->dl_btn), "cur-dl-pop"))) { gtk_widget_destroy(old); g_object_set_data(G_OBJECT(app->dl_btn), "cur-dl-pop", nullptr); }
    GtkWidget* pop = gtk_popover_new(app->dl_btn);
    gtk_popover_set_position(GTK_POPOVER(pop), GTK_POS_BOTTOM);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_widget_set_size_request(box, 350, -1);
    GtkWidget* title = gtk_label_new(g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS) ? "Downloads (~/Downloads)" : "Downloads (user/download)");
    gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
    gtk_box_pack_start(GTK_BOX(box), title, FALSE, FALSE, 2);
    GtkWidget* add_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* url_en = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(url_en), "https://... paste file URL");
    gtk_style_context_add_class(gtk_widget_get_style_context(url_en), "omnibox");
    g_object_set_data(G_OBJECT(app->dl_btn), "dl-entry", url_en);
    GtkWidget* go_btn = gtk_button_new_with_label("Download");
    gtk_style_context_add_class(gtk_widget_get_style_context(go_btn), "accent-btn");
    g_signal_connect(go_btn, "clicked", G_CALLBACK(on_dl_start_clicked), app);
    gtk_box_pack_start(GTK_BOX(add_row), url_en, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(add_row), go_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), add_row, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);
    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(scroll, -1, 220);
    GtkWidget* list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    fill_dl_list(app, list_box);
    g_object_set_data(G_OBJECT(pop), "dl-app", app);
    g_object_set_data(G_OBJECT(pop), "dl-list", list_box);
    guint _tid = g_timeout_add(500, on_dl_pop_tick, pop);
    g_object_set_data(G_OBJECT(pop), "dl-tid", GUINT_TO_POINTER(_tid));
    g_signal_connect(pop, "destroy", G_CALLBACK(on_dl_pop_destroy), nullptr);
    gtk_container_add(GTK_CONTAINER(scroll), list_box);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
    GtkWidget* fbtn = gtk_button_new_with_label("Open Downloads Folder");
    gtk_style_context_add_class(gtk_widget_get_style_context(fbtn), "drawer-btn");
    g_signal_connect(fbtn, "clicked", G_CALLBACK(on_dl_open_folder), app);
    gtk_box_pack_start(GTK_BOX(box), fbtn, FALSE, FALSE, 2);
    gtk_container_add(GTK_CONTAINER(pop), box);
    g_object_set_data(G_OBJECT(app->dl_btn), "cur-dl-pop", pop);
    gtk_widget_show_all(pop);
}
static void reopen_dl_pop(BrowserApp* a) { show_downloads_popover(a); }
static void on_star_clicked(GtkButton*, gpointer d) { show_favorites_popover(static_cast<BrowserApp*>(d)); }
static void on_dl_clicked(GtkButton*, gpointer d) { show_downloads_popover(static_cast<BrowserApp*>(d)); }
static void on_ext_clicked(GtkButton*, gpointer d) { open_external_current(static_cast<BrowserApp*>(d)); }
static void on_inc_clicked(GtkButton*, gpointer d) { auto* a = static_cast<BrowserApp*>(d); TabSlot* s = get_current_tab(a); if (!s) return; s->incognito = !s->incognito; if (s->web_view) { const gchar* u = webkit_web_view_get_uri(s->web_view); if (u && *u) s->url = u; gtk_widget_destroy(GTK_WIDGET(s->web_view)); s->web_view = nullptr; } if (!s->incognito && a->incognito_context) { bool any = false; for (TabSlot* x : a->tabs) if (x->incognito) { any = true; break; } if (!any) { g_object_unref(a->incognito_context); a->incognito_context = nullptr; } } wake_tab(s, nullptr); sync_toolbar_for_tab(a, s); save_session_state(a); update_ram_button(a); }
static void on_settings_clicked(GtkButton*, gpointer d) { toggle_settings_drawer(static_cast<BrowserApp*>(d)); }
static void on_url_activate(GtkEntry* e, gpointer d) { const gchar* t = gtk_entry_get_text(e); navigate_current(static_cast<BrowserApp*>(d), t ? t : ""); }
static void on_new_tab_clicked(GtkButton*, gpointer d) { auto* a = static_cast<BrowserApp*>(d); create_tab(a, a->config.home_url); gtk_widget_grab_focus(a->url_entry); }

static gboolean on_key_press(GtkWidget*, GdkEventKey* ev, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    if (ev->keyval == GDK_KEY_Escape) {
        if (a->settings_drawer && gtk_widget_get_visible(a->settings_drawer)) { gtk_widget_hide(a->settings_drawer); return TRUE; }
        if (a->cmd_palette && gtk_widget_get_visible(a->cmd_palette)) { close_command_palette(a); return TRUE; }
        if (a->find_bar && gtk_widget_get_visible(a->find_bar)) { close_find_bar(a); return TRUE; }
    }
    if ((ev->state & GDK_CONTROL_MASK) == 0) return FALSE;
    guint k = gdk_keyval_to_lower(ev->keyval);
    if ((ev->state & GDK_SHIFT_MASK) && k == GDK_KEY_n) { on_inc_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_l) { gtk_widget_grab_focus(a->url_entry); gtk_editable_select_region(GTK_EDITABLE(a->url_entry), 0, -1); return TRUE; }
    if (k == GDK_KEY_t) { on_new_tab_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_w) { close_tab_slot(a, get_current_tab(a)); return TRUE; }
    if (k == GDK_KEY_r) { on_reload_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_f) { toggle_find_bar(a); return TRUE; }
    if (k == GDK_KEY_p) { toggle_command_palette(a); return TRUE; }
    if (k == GDK_KEY_d) { on_star_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_e) { trigger_element_zapper(a); return TRUE; }
    if (k == GDK_KEY_j) { open_externally(a->downloads.download_dir, false); return TRUE; }
    if (k == GDK_KEY_comma) { toggle_settings_drawer(a); return TRUE; }
    if (k == GDK_KEY_plus || k == GDK_KEY_equal) { zoom_current_tab(a, 10); return TRUE; }
    if (k == GDK_KEY_minus) { zoom_current_tab(a, -10); return TRUE; }
    if (k == GDK_KEY_0) { zoom_current_tab(a, 0); return TRUE; }
    return FALSE;
}

static bool is_newer_ver(const std::string& lat, const std::string& cur) {
    int l1=0,l2=0,l3=0,c1=0,c2=0,c3=0;
    std::sscanf(lat.c_str(), "%d.%d.%d", &l1, &l2, &l3);
    std::sscanf(cur.c_str(), "%d.%d.%d", &c1, &c2, &c3);
    if (l1 != c1) return l1 > c1; if (l2 != c2) return l2 > c2; return l3 > c3;
}
static void on_upd_dl_click(GtkButton*, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    const char* u = static_cast<const char*>(g_object_get_data(G_OBJECT(a->login_bar), "upd-url"));
    if (u && *u) create_tab(a, std::string(u), nullptr, false);
    hide_login_prompt(a);
}
static void on_upd_done(GObject* src, GAsyncResult* res, gpointer d) {
    auto* app = static_cast<BrowserApp*>(d);
    GError* err = nullptr; GBytes* b = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
    if (err) { g_error_free(err); g_object_unref(src); return; }
    if (b && app->window && app->login_bar) {
        gsize sz = 0; const char* dt = static_cast<const char*>(g_bytes_get_data(b, &sz));
        JsonVal root;
        if (dt && sz > 2 && sz < 16384 && parse_json(std::string(dt, sz), root)) {
            std::string lat = root.get("latest") ? root.get("latest")->as_str() : "";
            std::string url = root.get("url") ? root.get("url")->as_str() : "https://github.com/Sasy-Dev/sasy-browser/releases/latest";
            if (!lat.empty() && is_newer_ver(lat, "1.5.1")) {
                gtk_label_set_text(GTK_LABEL(app->login_label), ("Update available: Sasy-Browser v" + lat).c_str());
                GList* ch = gtk_container_get_children(GTK_CONTAINER(app->login_box_actions));
                for (GList* l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data)); g_list_free(ch);
                g_object_set_data_full(G_OBJECT(app->login_bar), "upd-url", g_strdup(url.c_str()), g_free);
                GtkWidget* ub = gtk_button_new_with_label("Download"); gtk_style_context_add_class(gtk_widget_get_style_context(ub), "accent-btn");
                g_signal_connect(ub, "clicked", G_CALLBACK(on_upd_dl_click), app);
                GtkWidget* cb = make_icon_btn("✕", "Dismiss"); g_signal_connect(cb, "clicked", G_CALLBACK(on_hide_login_clicked), app);
                gtk_box_pack_start(GTK_BOX(app->login_box_actions), ub, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(app->login_box_actions), cb, FALSE, FALSE, 0);
                gtk_widget_set_no_show_all(app->login_bar, FALSE); gtk_widget_show_all(app->login_bar);
            }
        }
    }
    if (b) g_bytes_unref(b); g_object_unref(src);
}
static gboolean start_update_check_once(gpointer d) {
    auto* app = static_cast<BrowserApp*>(d);
    if (!app || !app->config.check_updates) return G_SOURCE_REMOVE;
    SoupSession* s = soup_session_new(); soup_session_set_timeout(s, 5);
    SoupMessage* m = soup_message_new("GET", "https://raw.githubusercontent.com/Sasy-Dev/sasy-browser/main/version.json");
    if (!m) { g_object_unref(s); return G_SOURCE_REMOVE; }
    soup_session_send_and_read_async(s, m, G_PRIORITY_LOW, nullptr, on_upd_done, app); g_object_unref(m);
    return G_SOURCE_REMOVE;
}
void build_browser_window(BrowserApp* app) {
    app->css_provider = gtk_css_provider_new();
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(app->css_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    app->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app->window), "Sasy-Browser");
    gtk_window_set_icon_name(GTK_WINDOW(app->window), "sasy-browser");
    gtk_window_set_default_size(GTK_WINDOW(app->window), 1200, 720);

    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(app->window), root);

    GtkWidget* strip_scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_style_context_add_class(gtk_widget_get_style_context(strip_scroll), "tab-strip-scroll");
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(strip_scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_widget_add_events(strip_scroll, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(strip_scroll, "scroll-event", G_CALLBACK(on_tab_strip_scroll), nullptr);
    app->tab_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->tab_bar), "tab-strip");
    GtkWidget* new_tab_btn = make_icon_btn("+", "New tab (Ctrl+T)");
    gtk_box_pack_start(GTK_BOX(app->tab_bar), new_tab_btn, FALSE, FALSE, 2);
    gtk_container_add(GTK_CONTAINER(strip_scroll), app->tab_bar);

    GtkWidget* toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
    gtk_style_context_add_class(gtk_widget_get_style_context(toolbar), "nav-toolbar");
    app->back_btn = make_icon_btn("←", "Back");
    app->forward_btn = make_icon_btn("→", "Forward");
    app->reload_btn = make_icon_btn("↻", "Reload (Ctrl+R)");
    GtkWidget* home_btn = make_icon_btn("⌂", "Home (Bing)");
    app->url_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->url_entry), "Search with Bing or enter URL...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->url_entry), "omnibox");

    app->star_btn = make_icon_btn("☆", "Bookmark (Ctrl+D)");
    app->dl_btn = make_icon_btn("↓", "Downloads (Ctrl+J)");
    GtkWidget* ext_btn = make_icon_btn("↗", "Open in default app");
    app->inc_btn = make_icon_btn("INC", "Toggle Incognito on current tab (Ctrl+Shift+N)");
    app->ram_btn = make_icon_btn("...", "Real PSS RAM");
    GtkWidget* set_btn = make_icon_btn("⋮", "Settings (Ctrl+,)");

    gtk_box_pack_start(GTK_BOX(toolbar), app->back_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->forward_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->reload_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), home_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->url_entry, TRUE, TRUE, 6);
    gtk_box_pack_start(GTK_BOX(toolbar), app->star_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->dl_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), ext_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->inc_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->ram_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), set_btn, FALSE, FALSE, 0);

    app->progress_bar = gtk_progress_bar_new();
    gtk_widget_set_no_show_all(app->progress_bar, TRUE);

    app->find_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->find_bar), "find-bar");
    gtk_widget_set_no_show_all(app->find_bar, TRUE);
    app->find_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->find_entry), "Find in page...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->find_entry), "omnibox");
    GtkWidget* find_prev = make_icon_btn("▲", "Previous");
    GtkWidget* find_next = make_icon_btn("▼", "Next");
    app->find_label = gtk_label_new("");
    GtkWidget* find_close = make_icon_btn("✕", "Close");
    gtk_box_pack_start(GTK_BOX(app->find_bar), app->find_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->find_bar), find_prev, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->find_bar), find_next, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->find_bar), app->find_label, FALSE, FALSE, 6);
    gtk_box_pack_end(GTK_BOX(app->find_bar), find_close, FALSE, FALSE, 0);

    app->login_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->login_bar), "find-bar");
    gtk_widget_set_no_show_all(app->login_bar, TRUE);
    app->login_label = gtk_label_new("");
    app->login_box_actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(app->login_bar), app->login_label, FALSE, FALSE, 10);
    gtk_box_pack_end(GTK_BOX(app->login_bar), app->login_box_actions, FALSE, FALSE, 0);

    app->cmd_palette = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->cmd_palette), "find-bar");
    gtk_widget_set_no_show_all(app->cmd_palette, TRUE);
    app->cmd_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->cmd_entry), "> Type a command, tab, or bookmark...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->cmd_entry), "omnibox");
    app->cmd_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->cmd_list), "cmd-list");
    gtk_box_pack_start(GTK_BOX(app->cmd_palette), app->cmd_entry, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(app->cmd_palette), app->cmd_list, FALSE, FALSE, 2);

    // Floating Settings Overlay Drawer (web page keeps running underneath!)
    app->notebook = gtk_notebook_new();
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(app->notebook), FALSE);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(app->notebook), FALSE);

    app->settings_drawer = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(app->settings_drawer), FALSE);
    gtk_widget_set_margin_top(app->settings_drawer, 12);
    gtk_widget_set_margin_end(app->settings_drawer, 12);
    g_signal_connect(app->settings_drawer, "button-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventButton*, gpointer){ return TRUE; }), nullptr);
    GtkWidget* sd_inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_add(GTK_CONTAINER(app->settings_drawer), sd_inner);
    gtk_style_context_add_class(gtk_widget_get_style_context(sd_inner), "settings-drawer");
    gtk_widget_set_size_request(sd_inner, 290, -1);
    gtk_widget_set_halign(app->settings_drawer, GTK_ALIGN_END);
    gtk_widget_set_valign(app->settings_drawer, GTK_ALIGN_START);
    gtk_widget_set_no_show_all(app->settings_drawer, TRUE);

    GtkWidget* sd_head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* sd_title = gtk_label_new("Settings");
    GtkWidget* sd_close = make_icon_btn("✕", "Close");
    gtk_box_pack_start(GTK_BOX(sd_head), sd_title, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(sd_head), sd_close, FALSE, FALSE, 0);

    GtkWidget* eng_lbl = gtk_label_new("Search Engine");
    gtk_label_set_xalign(GTK_LABEL(eng_lbl), 0.0f);
    app->settings_engine_combo = gtk_combo_box_text_new();
    const char* eng_names[] = { "Bing", "DuckDuckGo", "Google", "Brave Search", "Startpage", "Ecosia" };
    const char* eng_ids[] = { "bing", "duckduckgo", "google", "brave", "startpage", "ecosia" };
    int active_e = 0;
    for (int i = 0; i < 6; ++i) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app->settings_engine_combo), eng_names[i]);
        if (app->config.search_engine == eng_ids[i]) active_e = i;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(app->settings_engine_combo), active_e);

    GtkWidget* thm_lbl = gtk_label_new("Browser & Search Theme");
    gtk_label_set_xalign(GTK_LABEL(thm_lbl), 0.0f);
    app->settings_theme_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app->settings_theme_combo), "Black (Dark)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app->settings_theme_combo), "White (Light)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(app->settings_theme_combo), is_light_theme(app->config) ? 1 : 0);

    gtk_box_pack_start(GTK_BOX(sd_inner), sd_head, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), eng_lbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(sd_inner), app->settings_engine_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), thm_lbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(sd_inner), app->settings_theme_combo, FALSE, FALSE, 0);
    GtkWidget* sd_sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(sd_inner), sd_sep, FALSE, FALSE, 4);
    GtkWidget* mini_chk = gtk_check_button_new_with_label("Ultra-Light Engine (Text-only, ~60 MB)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(mini_chk), app->config.mini_mode);
    g_signal_connect(mini_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); if (gtk_toggle_button_get_active(b) != a->config.mini_mode) toggle_mini_mode(a); }), app);
    GtkWidget* js_chk = gtk_check_button_new_with_label("Disable Website Scripts (Block popups)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(js_chk), app->config.disable_js);
    g_signal_connect(js_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); a->config.disable_js = gtk_toggle_button_get_active(b); save_config(a->config, a->config_path); apply_policies_all_tabs(a); if (WebKitWebView* wv = get_current_webview(a)) webkit_web_view_reload(wv); }), app);
    GtkWidget* img_chk = gtk_check_button_new_with_label("Block Images (Save data & RAM)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(img_chk), app->config.block_images);
    g_signal_connect(img_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); bool v = gtk_toggle_button_get_active(b); if (v != a->config.block_images) { a->config.block_images = v; save_config(a->config, a->config_path); apply_policies_all_tabs(a); if (a->web_context) webkit_web_context_clear_cache(a->web_context); if (WebKitWebView* wv = get_current_webview(a)) webkit_web_view_reload_bypass_cache(wv); } }), app);
    GtkWidget* adb_chk = gtk_check_button_new_with_label("Adblock (Block ads & trackers)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(adb_chk), app->config.adblock_enabled);
    g_signal_connect(adb_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); bool v = gtk_toggle_button_get_active(b); if (v != a->config.adblock_enabled) { a->config.adblock_enabled = v; save_config(a->config, a->config_path); apply_policies_all_tabs(a); if (WebKitWebView* wv = get_current_webview(a)) webkit_web_view_reload(wv); } }), app);
    GtkWidget* cook_chk = gtk_check_button_new_with_label("Auto-Delete Cookies (Wipe on exit)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cook_chk), app->config.zero_cookies);
    g_signal_connect(cook_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); a->config.zero_cookies = gtk_toggle_button_get_active(b); save_config(a->config, a->config_path); if (a->config.zero_cookies) clear_browser_cookies(a); }), app);
    GtkWidget* nojit_chk = gtk_check_button_new_with_label("Low Memory Mode (Restart browser)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(nojit_chk), app->config.low_ram_jit);
    g_signal_connect(nojit_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); bool v = gtk_toggle_button_get_active(b); if (v != a->config.low_ram_jit) { a->config.low_ram_jit = v; save_config(a->config, a->config_path); } }), app);
    GtkWidget* rdr_chk = gtk_check_button_new_with_label("Reader View (Clean article text)");
    g_signal_connect(rdr_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); if (TabSlot* s = get_current_tab(a)) { if (gtk_toggle_button_get_active(b) != s->reader_active) toggle_reader_mode_view(a, s); } }), app);
    GtkWidget* upd_chk = gtk_check_button_new_with_label("Check for Updates");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(upd_chk), app->config.check_updates);
    g_signal_connect(upd_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer d){ auto* a = static_cast<BrowserApp*>(d); bool v = gtk_toggle_button_get_active(b); if (v != a->config.check_updates) { a->config.check_updates = v; save_config(a->config, a->config_path); } }), app);
    g_object_set_data(G_OBJECT(app->settings_drawer), "mini-chk", mini_chk);
    g_object_set_data(G_OBJECT(app->settings_drawer), "js-chk", js_chk);
    g_object_set_data(G_OBJECT(app->settings_drawer), "img-chk", img_chk);
    g_object_set_data(G_OBJECT(app->settings_drawer), "adb-chk", adb_chk);
    g_object_set_data(G_OBJECT(app->settings_drawer), "cook-chk", cook_chk);
    g_object_set_data(G_OBJECT(app->settings_drawer), "nojit-chk", nojit_chk);
    g_object_set_data(G_OBJECT(app->settings_drawer), "rdr-chk", rdr_chk);
    g_object_set_data(G_OBJECT(app->settings_drawer), "upd-chk", upd_chk);
    gtk_box_pack_start(GTK_BOX(sd_inner), mini_chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), js_chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), img_chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), adb_chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), cook_chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), nojit_chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), rdr_chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sd_inner), upd_chk, FALSE, FALSE, 0);
    GtkWidget* zap_btn = gtk_button_new_with_label("Zap Element (Ctrl+E)");
    gtk_style_context_add_class(gtk_widget_get_style_context(zap_btn), "drawer-btn");
    g_signal_connect(zap_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ auto* a = static_cast<BrowserApp*>(d); gtk_widget_hide(a->settings_drawer); gtk_widget_set_no_show_all(a->settings_drawer, TRUE); trigger_element_zapper(a); }), app);
    GtkWidget* info_btn = gtk_button_new_with_label("Browser Info & Zaps");
    gtk_style_context_add_class(gtk_widget_get_style_context(info_btn), "drawer-btn");
    g_signal_connect(info_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ auto* a = static_cast<BrowserApp*>(d); gtk_widget_hide(a->settings_drawer); gtk_widget_set_no_show_all(a->settings_drawer, TRUE); navigate_current(a, "info://sasy.browser/"); }), app);
    GtkWidget* clr_btn = gtk_button_new_with_label("Clear Cache (Free RAM)");
    gtk_style_context_add_class(gtk_widget_get_style_context(clr_btn), "drawer-btn");
    g_signal_connect(clr_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ auto* a = static_cast<BrowserApp*>(d); if (a->web_context) webkit_web_context_clear_cache(a->web_context); if (a->incognito_context) webkit_web_context_clear_cache(a->incognito_context); update_ram_button(a); }), app);
    gtk_box_pack_start(GTK_BOX(sd_inner), zap_btn, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(sd_inner), info_btn, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(sd_inner), clr_btn, FALSE, FALSE, 2);
    GtkWidget* overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(overlay), app->notebook);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), app->settings_drawer);

    gtk_box_pack_start(GTK_BOX(root), strip_scroll, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), toolbar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->progress_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->find_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->login_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->cmd_palette, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), overlay, TRUE, TRUE, 0);

    apply_gtk_theme(app);
    update_mini_button(app);
    update_dl_button(app);
    update_ram_button(app);
    app->ram_timer_id = g_timeout_add_seconds(3, on_ram_timer, app);
    if (app->config.check_updates) g_timeout_add_seconds(2, start_update_check_once, app);

    g_signal_connect(app->window, "destroy", G_CALLBACK(gtk_main_quit), nullptr);
    g_signal_connect(app->window, "key-press-event", G_CALLBACK(on_key_press), app);
    g_signal_connect(app->back_btn, "clicked", G_CALLBACK(on_back_clicked), app);
    g_signal_connect(app->forward_btn, "clicked", G_CALLBACK(on_forward_clicked), app);
    g_signal_connect(app->reload_btn, "clicked", G_CALLBACK(on_reload_clicked), app);
    g_signal_connect(home_btn, "clicked", G_CALLBACK(on_home_clicked), app);
    g_signal_connect(app->url_entry, "activate", G_CALLBACK(on_url_activate), app);
    g_signal_connect(new_tab_btn, "clicked", G_CALLBACK(on_new_tab_clicked), app);
    g_signal_connect(app->star_btn, "clicked", G_CALLBACK(on_star_clicked), app);
    g_signal_connect(app->dl_btn, "clicked", G_CALLBACK(on_dl_clicked), app);
    g_signal_connect(ext_btn, "clicked", G_CALLBACK(on_ext_clicked), app);
    g_signal_connect(app->inc_btn, "clicked", G_CALLBACK(on_inc_clicked), app);
    g_signal_connect(app->ram_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ update_ram_button(static_cast<BrowserApp*>(d)); }), app);
    g_signal_connect(set_btn, "clicked", G_CALLBACK(on_settings_clicked), app);
    g_signal_connect(sd_close, "clicked", G_CALLBACK(on_settings_clicked), app);
    g_signal_connect(app->settings_engine_combo, "changed", G_CALLBACK(on_settings_changed), app);
    g_signal_connect(app->settings_theme_combo, "changed", G_CALLBACK(on_settings_changed), app);
    g_signal_connect(app->notebook, "switch-page", G_CALLBACK(on_switch_page), app);
    g_signal_connect(app->cmd_entry, "changed", G_CALLBACK(on_cmd_entry_changed), app);
    g_signal_connect(app->find_entry, "activate", G_CALLBACK(+[](GtkEntry*, gpointer p) { find_in_current_tab(static_cast<BrowserApp*>(p), true); }), app);
    g_signal_connect(find_next, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) { find_in_current_tab(static_cast<BrowserApp*>(p), true); }), app);
    g_signal_connect(find_prev, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) { find_in_current_tab(static_cast<BrowserApp*>(p), false); }), app);
    g_signal_connect(find_close, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) { close_find_bar(static_cast<BrowserApp*>(p)); }), app);
}
