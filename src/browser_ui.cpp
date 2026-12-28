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
    if (!s || s->sleeping) return;

    if (s->mini_view) {
        int n = mini_find(s->mini_view, q, forward);
        if (q.empty()) gtk_label_set_text(GTK_LABEL(app->find_label), "");
        else if (n == 0) gtk_label_set_text(GTK_LABEL(app->find_label), "0 matches");
        else gtk_label_set_text(GTK_LABEL(app->find_label),
                                (std::to_string(s->mini_view->find_match_index + 1) + "/" + std::to_string(n)).c_str());
    } else if (s->web_view) {
        WebKitFindController* fc = webkit_web_view_get_find_controller(s->web_view);
        if (q.empty()) { webkit_find_controller_search_finish(fc); gtk_label_set_text(GTK_LABEL(app->find_label), ""); return; }
        const gchar* cur = webkit_find_controller_get_search_text(fc);
        if (!cur || q != cur) {
            webkit_find_controller_search(fc, q.c_str(),
                WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND, 500);
            gtk_label_set_text(GTK_LABEL(app->find_label), "Searching");
        } else if (forward) webkit_find_controller_search_next(fc);
        else webkit_find_controller_search_previous(fc);
    }
}

void toggle_find_bar(BrowserApp* app) {
    if (!app || !app->find_bar) return;
    gtk_widget_show_all(app->find_bar);
    gtk_widget_grab_focus(app->find_entry);
    gtk_editable_select_region(GTK_EDITABLE(app->find_entry), 0, -1);
}

void close_find_bar(BrowserApp* app) {
    if (!app || !app->find_bar) return;
    TabSlot* s = get_current_tab(app);
    if (s && s->mini_view) mini_clear_find(s->mini_view);
    if (s && s->web_view) webkit_find_controller_search_finish(webkit_web_view_get_find_controller(s->web_view));
    gtk_label_set_text(GTK_LABEL(app->find_label), "");
    gtk_widget_hide(app->find_bar);
}

static void on_switch_page(GtkNotebook*, GtkWidget* page, guint, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    if (!page) return;
    auto* slot = static_cast<TabSlot*>(g_object_get_data(G_OBJECT(page), "tab-slot"));
    if (!slot) return;
    if (slot->sleeping) wake_tab(slot);
    sync_toolbar_for_tab(app, slot);
    schedule_sleep_inactive_tabs(app);
}

static void on_back_clicked(GtkButton*, gpointer d) {
    TabSlot* s = get_current_tab(static_cast<BrowserApp*>(d));
    if (!s || s->sleeping) return;
    if (s->mini_view) mini_go_back(s->mini_view);
    else if (s->web_view) webkit_web_view_go_back(s->web_view);
}
static void on_forward_clicked(GtkButton*, gpointer d) {
    TabSlot* s = get_current_tab(static_cast<BrowserApp*>(d));
    if (!s || s->sleeping) return;
    if (s->mini_view) mini_go_forward(s->mini_view);
    else if (s->web_view) webkit_web_view_go_forward(s->web_view);
}
static void on_reload_clicked(GtkButton*, gpointer d) {
    TabSlot* s = get_current_tab(static_cast<BrowserApp*>(d));
    if (!s) return;
    if (s->sleeping || (!s->web_view && !s->mini_view)) wake_tab(s);
    else if (s->mini_view) s->mini_view->loading ? mini_stop(s->mini_view) : mini_reload(s->mini_view);
    else if (s->web_view) webkit_web_view_is_loading(s->web_view) ? webkit_web_view_stop_loading(s->web_view) : webkit_web_view_reload(s->web_view);
}
static void on_home_clicked(GtkButton*, gpointer d) { auto* a = static_cast<BrowserApp*>(d); navigate_current(a, a->config.home_url); }
static void on_star_clicked(GtkButton*, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    TabSlot* s = get_current_tab(a);
    if (!s || s->url.empty()) return;
    bool added = toggle_bookmark(a->user_data, s->url, s->title);
    update_star_button(a);
    if (s->web_view) show_js_toast(s->web_view, added ? "Bookmarked!" : "Bookmark removed");
}
static void on_dl_clicked(GtkButton*, gpointer d) { navigate_current(static_cast<BrowserApp*>(d), "sasy://downloads"); }
static void on_ext_clicked(GtkButton*, gpointer d) { open_external_current(static_cast<BrowserApp*>(d)); }
static void on_mpv_clicked(GtkButton*, gpointer d) { play_current_in_mpv(static_cast<BrowserApp*>(d)); }
static void on_inc_clicked(GtkButton*, gpointer d) { auto* a = static_cast<BrowserApp*>(d); create_tab(a, a->config.home_url, nullptr, true); gtk_widget_grab_focus(a->url_entry); }
static void on_lite_clicked(GtkButton*, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    TabSlot* s = get_current_tab(a);
    switch_current_tab_engine(a, !(s && s->mini_view != nullptr));
}
static void on_ram_clicked(GtkButton*, gpointer d) { trim_browser_ram(static_cast<BrowserApp*>(d), true); }
static void on_settings_clicked(GtkButton*, gpointer d) { navigate_current(static_cast<BrowserApp*>(d), "sasy://settings"); }
static void on_account_clicked(GtkButton*, gpointer d) { navigate_current(static_cast<BrowserApp*>(d), "sasy://account"); }
static void on_url_activate(GtkEntry* e, gpointer d) { const gchar* t = gtk_entry_get_text(e); navigate_current(static_cast<BrowserApp*>(d), t ? t : ""); }
static void on_new_tab_clicked(GtkButton*, gpointer d) { auto* a = static_cast<BrowserApp*>(d); create_tab(a, a->config.home_url); gtk_widget_grab_focus(a->url_entry); }

static gboolean on_key_press(GtkWidget*, GdkEventKey* ev, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    if (ev->keyval == GDK_KEY_Escape && a->find_bar && gtk_widget_get_visible(a->find_bar)) { close_find_bar(a); return TRUE; }
    if ((ev->state & GDK_CONTROL_MASK) == 0) return FALSE;
    guint k = gdk_keyval_to_lower(ev->keyval);
    if ((ev->state & GDK_SHIFT_MASK) && k == GDK_KEY_n) { on_inc_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_l) { gtk_widget_grab_focus(a->url_entry); gtk_editable_select_region(GTK_EDITABLE(a->url_entry), 0, -1); return TRUE; }
    if (k == GDK_KEY_t) { on_new_tab_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_w) { close_tab_slot(a, get_current_tab(a)); return TRUE; }
    if (k == GDK_KEY_r) { on_reload_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_f) { toggle_find_bar(a); return TRUE; }
    if (k == GDK_KEY_d) { on_star_clicked(nullptr, a); return TRUE; }
    if (k == GDK_KEY_h) { navigate_current(a, "sasy://history"); return TRUE; }
    if (k == GDK_KEY_j) { navigate_current(a, "sasy://downloads"); return TRUE; }
    if (k == GDK_KEY_m) { play_current_in_mpv(a); return TRUE; }
    if (k == GDK_KEY_comma) { navigate_current(a, "sasy://settings"); return TRUE; }
    if (k == GDK_KEY_plus || k == GDK_KEY_equal) { zoom_current_tab(a, 10); return TRUE; }
    if (k == GDK_KEY_minus) { zoom_current_tab(a, -10); return TRUE; }
    if (k == GDK_KEY_0) { zoom_current_tab(a, 0); return TRUE; }
    return FALSE;
}

struct ProfilePickData {
    BrowserApp* app = nullptr;
    LoginCredential cred;
};

static void on_save_login_clicked(GtkButton*, gpointer d) {
    auto* a = static_cast<BrowserApp*>(d);
    std::string m = a->config.pin_hash.empty() ? "default_master_key" : a->config.pin_hash;
    save_login(a->db, m, a->pending_save_origin, a->pending_save_user, a->pending_save_pass);
    hide_login_prompt(a);
    if (WebKitWebView* v = get_current_webview(a)) show_js_toast(v, "Password saved securely!");
}

static void on_hide_login_clicked(GtkButton*, gpointer d) {
    hide_login_prompt(static_cast<BrowserApp*>(d));
}

static void on_profile_picked(GtkButton*, gpointer d) {
    auto* p = static_cast<ProfilePickData*>(d);
    BrowserApp* a = p->app;
    std::string u = p->cred.username;
    std::string pass = p->cred.password;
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
    app->pending_save_origin.clear();
    app->pending_save_user.clear();
    app->pending_save_pass.clear();
}

void show_save_login_prompt(BrowserApp* app, const std::string& origin, const std::string& user, const std::string& pass) {
    if (!app || !app->login_bar) return;
    app->pending_save_origin = origin;
    app->pending_save_user = user;
    app->pending_save_pass = pass;

    std::string text = "Save password for " + origin + "? (Username: " + user + ")";
    gtk_label_set_text(GTK_LABEL(app->login_label), text.c_str());

    GList* children = gtk_container_get_children(GTK_CONTAINER(app->login_box_actions));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    GtkWidget* save_btn = gtk_button_new_with_label("Save");
    gtk_style_context_add_class(gtk_widget_get_style_context(save_btn), "accent-btn");
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_login_clicked), app);

    GtkWidget* never_btn = gtk_button_new_with_label("Never for this site");
    gtk_button_set_relief(GTK_BUTTON(never_btn), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(never_btn), "icon-btn");
    g_signal_connect(never_btn, "clicked", G_CALLBACK(on_hide_login_clicked), app);

    GtkWidget* close_btn = gtk_button_new_with_label("✕");
    gtk_button_set_relief(GTK_BUTTON(close_btn), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(close_btn), "icon-btn");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_hide_login_clicked), app);

    gtk_box_pack_start(GTK_BOX(app->login_box_actions), save_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->login_box_actions), never_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->login_box_actions), close_btn, FALSE, FALSE, 0);
    gtk_widget_show_all(app->login_bar);
}

void show_choose_profile_prompt(BrowserApp* app, const std::string& origin, const std::vector<LoginCredential>& logins) {
    if (!app || !app->login_bar || logins.empty()) return;

    std::string text = "Choose account for " + origin + ":";
    gtk_label_set_text(GTK_LABEL(app->login_label), text.c_str());

    GList* children = gtk_container_get_children(GTK_CONTAINER(app->login_box_actions));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    for (const auto& log : logins) {
        GtkWidget* user_btn = gtk_button_new_with_label(log.username.c_str());
        gtk_style_context_add_class(gtk_widget_get_style_context(user_btn), "accent-btn");

        auto* pdata = new ProfilePickData{app, log};
        g_signal_connect(user_btn, "clicked", G_CALLBACK(on_profile_picked), pdata);

        gtk_box_pack_start(GTK_BOX(app->login_box_actions), user_btn, FALSE, FALSE, 0);
    }

    GtkWidget* close_btn = gtk_button_new_with_label("✕");
    gtk_button_set_relief(GTK_BUTTON(close_btn), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(close_btn), "icon-btn");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_hide_login_clicked), app);

    gtk_box_pack_start(GTK_BOX(app->login_box_actions), close_btn, FALSE, FALSE, 0);
    gtk_widget_show_all(app->login_bar);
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
    GtkWidget* home_btn = make_icon_btn("⌂", "Home");
    app->url_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->url_entry), "Search the web or type a URL...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->url_entry), "omnibox");

    app->star_btn = make_icon_btn("☆", "Bookmark (Ctrl+D)");
    app->dl_btn = make_icon_btn("↓", "Downloads (Ctrl+J)");
    GtkWidget* ext_btn = make_icon_btn("↗", "Open in default system app (xdg-open)");
    GtkWidget* mpv_btn = make_icon_btn("▶", "Play video in mpv (Ctrl+M)");
    app->inc_btn = make_icon_btn("INC", "New Incognito tab (Ctrl+Shift+N)");
    app->lite_btn = make_icon_btn("Mini", "Switch Mini / WebKit");
    app->ram_btn = make_icon_btn("...", "Click to trim RAM");
    GtkWidget* set_btn = make_icon_btn("⋮", "Settings (Ctrl+,)");
    GtkWidget* acc_btn = make_icon_btn("☺", "Account");

    gtk_box_pack_start(GTK_BOX(toolbar), app->back_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->forward_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->reload_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), home_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->url_entry, TRUE, TRUE, 6);
    gtk_box_pack_start(GTK_BOX(toolbar), app->star_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->dl_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), ext_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), mpv_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->inc_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->lite_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), app->ram_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), set_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), acc_btn, FALSE, FALSE, 0);

    app->progress_bar = gtk_progress_bar_new();
    gtk_widget_set_no_show_all(app->progress_bar, TRUE);

    // Global Find Bar (Ctrl+F)
    app->find_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->find_bar), "find-bar");
    gtk_widget_set_no_show_all(app->find_bar, TRUE);
    app->find_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->find_entry), "Find in page...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->find_entry), "omnibox");
    GtkWidget* find_prev = make_icon_btn("▲", "Previous match");
    GtkWidget* find_next = make_icon_btn("▼", "Next match");
    app->find_label = gtk_label_new("");
    GtkWidget* find_close = make_icon_btn("✕", "Close (Esc)");
    gtk_box_pack_start(GTK_BOX(app->find_bar), app->find_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->find_bar), find_prev, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->find_bar), find_next, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->find_bar), app->find_label, FALSE, FALSE, 6);
    gtk_box_pack_end(GTK_BOX(app->find_bar), find_close, FALSE, FALSE, 0);

    app->notebook = gtk_notebook_new();
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(app->notebook), FALSE);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(app->notebook), FALSE);

    gtk_box_pack_start(GTK_BOX(root), strip_scroll, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), toolbar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->progress_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->find_bar, FALSE, FALSE, 0);
    // Login / Multi-profile bar
    app->login_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->login_bar), "find-bar");
    gtk_widget_set_no_show_all(app->login_bar, TRUE);
    app->login_label = gtk_label_new("");
    app->login_box_actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(app->login_bar), app->login_label, FALSE, FALSE, 10);
    gtk_box_pack_end(GTK_BOX(app->login_bar), app->login_box_actions, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->login_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app->notebook, TRUE, TRUE, 0);

    apply_gtk_theme(app);
    update_lite_button(app);
    update_dl_button(app);
    update_ram_button(app);
    app->ram_timer_id = g_timeout_add_seconds(3, on_ram_timer, app);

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
    g_signal_connect(mpv_btn, "clicked", G_CALLBACK(on_mpv_clicked), app);
    g_signal_connect(app->inc_btn, "clicked", G_CALLBACK(on_inc_clicked), app);
    g_signal_connect(app->lite_btn, "clicked", G_CALLBACK(on_lite_clicked), app);
    g_signal_connect(app->ram_btn, "clicked", G_CALLBACK(on_ram_clicked), app);
    g_signal_connect(set_btn, "clicked", G_CALLBACK(on_settings_clicked), app);
    g_signal_connect(acc_btn, "clicked", G_CALLBACK(on_account_clicked), app);
    g_signal_connect(app->notebook, "switch-page", G_CALLBACK(on_switch_page), app);
    g_signal_connect(app->find_entry, "activate", G_CALLBACK(+[](GtkEntry*, gpointer p) { find_in_current_tab(static_cast<BrowserApp*>(p), true); }), app);
    g_signal_connect(find_next, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) { find_in_current_tab(static_cast<BrowserApp*>(p), true); }), app);
    g_signal_connect(find_prev, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) { find_in_current_tab(static_cast<BrowserApp*>(p), false); }), app);
    g_signal_connect(find_close, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) { close_find_bar(static_cast<BrowserApp*>(p)); }), app);
}
