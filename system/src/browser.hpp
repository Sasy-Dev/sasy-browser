#include "mini_engine.hpp"
#include "backup.hpp"
#pragma once

#include "blocker.hpp"
#include "config.hpp"
#include "db.hpp"
#include "downloads.hpp"
#include "extensions.hpp"
#include "notify.hpp"
#include "pages.hpp"
#include "passwords.hpp"
#include "search.hpp"
#include "session.hpp"
#include "site_prefs.hpp"
#include "userdata.hpp"

#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <functional>
#include <string>
#include <vector>

struct BrowserApp;

struct TabSlot {
    BrowserApp* app = nullptr;
    GtkWidget* container = nullptr;
    GtkWidget* tab_pill = nullptr;
    GtkWidget* tab_label = nullptr;
    WebKitWebView* web_view = nullptr;
    MiniView* mini_view = nullptr;
    bool force_webkit = false;
    std::string url;
    std::string title = "New Tab";
    bool reader_active = false;
    bool incognito = false;
    bool loading = false;
    bool playing_audio = false;
    bool muted = false;
};

struct BrowserApp {
    GtkWidget* window = nullptr;
    GtkWidget* tab_bar = nullptr;
    GtkWidget* notebook = nullptr;
    GtkWidget* url_entry = nullptr;
    GtkWidget* back_btn = nullptr;
    GtkWidget* forward_btn = nullptr;
    GtkWidget* reload_btn = nullptr;
    GtkWidget* star_btn = nullptr;
    GtkWidget* dl_btn = nullptr;
    GtkWidget* inc_btn = nullptr;
    GtkWidget* mini_btn = nullptr;
    GtkWidget* reader_btn = nullptr;
    GtkWidget* ram_btn = nullptr;
    guint ram_timer_id = 0;
    GtkWidget* progress_bar = nullptr;
    GtkWidget* find_bar = nullptr;
    GtkWidget* find_entry = nullptr;
    GtkWidget* find_label = nullptr;
    GtkWidget* login_bar = nullptr;
    GtkWidget* login_label = nullptr;
    GtkWidget* login_box_actions = nullptr;
    GtkWidget* cmd_palette = nullptr;
    GtkWidget* cmd_entry = nullptr;
    GtkWidget* cmd_list = nullptr;
    GtkWidget* settings_drawer = nullptr;
    GtkWidget* settings_engine_combo = nullptr;
    GtkWidget* settings_theme_combo = nullptr;
    GtkCssProvider* css_provider = nullptr;
    WebKitWebContext* web_context = nullptr;
    WebKitWebContext* incognito_context = nullptr;
    ContentFilters filters;
    AppDatabase db;
    BrowserConfig config;
    SearchIndex search_index;
    UserData user_data;
    DownloadManager downloads;
    LiveSearchViewState live_state;
    std::vector<TabSlot*> tabs;
    std::vector<std::string> cookie_domains;
    std::string config_path;
    std::string pending_save_origin;
    std::string pending_save_user;
    std::string pending_save_pass;
    std::string last_backup_msg;
    std::string last_easylist_msg;
    int zoom_pct = 100;
};

// browser_theme.cpp
void show_js_toast(WebKitWebView* view, const std::string& msg, bool is_err = false);
void apply_webview_background(const BrowserApp* app, WebKitWebView* view);
void update_mini_button(BrowserApp* app);
void update_star_button(BrowserApp* app);
void update_dl_button(BrowserApp* app);
void update_ram_button(BrowserApp* app);
gboolean on_ram_timer(gpointer user_data);
void apply_ucm_policies(const BrowserApp* app, WebKitUserContentManager* ucm);
void apply_policies_all_tabs(const BrowserApp* app);
void apply_gtk_theme(BrowserApp* app);
void toggle_reader_mode_view(BrowserApp* app, TabSlot* slot);
void clear_browser_cookies(BrowserApp* app);
void refresh_cookie_domains(BrowserApp* app, std::function<void()> on_done);
void delete_domain_cookies(BrowserApp* app, const std::string& domain, std::function<void()> on_done);

// browser_bridge.cpp
void index_loaded_page(BrowserApp* app, WebKitWebView* view);
void on_mybrowser_scheme(WebKitURISchemeRequest* request, gpointer user_data);
void on_script_message(WebKitUserContentManager* ucm, WebKitJavascriptResult* js_result, gpointer user_data);
void on_ext_script_message(WebKitUserContentManager* ucm, WebKitJavascriptResult* js_result, gpointer user_data);

// browser_tabs.cpp
TabSlot* get_current_tab(BrowserApp* app);
WebKitWebView* get_current_webview(BrowserApp* app);
void update_tab_label(TabSlot* slot);
void refresh_tab_strip_active(BrowserApp* app);
void select_tab_slot(BrowserApp* app, TabSlot* slot);
void sync_toolbar_for_tab(BrowserApp* app, TabSlot* slot);
void navigate_current(BrowserApp* app, const std::string& raw_input);
void close_tab_slot(BrowserApp* app, TabSlot* slot);
void close_other_tabs(BrowserApp* app, TabSlot* keep);
void duplicate_tab_slot(BrowserApp* app, TabSlot* slot);
void detach_tab_to_new_window(BrowserApp* app, TabSlot* slot);
void reorder_tab_slot(BrowserApp* app, TabSlot* dragged, TabSlot* target);
void wake_tab(TabSlot* slot, WebKitWebView* related_view = nullptr);
WebKitWebContext* ensure_web_context(BrowserApp* app, bool incognito);
void toggle_mini_mode(BrowserApp* app);
void zoom_current_tab(BrowserApp* app, int delta);
void open_external_current(BrowserApp* app);
void save_session_state(BrowserApp* app);
void restore_session_state(BrowserApp* app);
TabSlot* create_tab(BrowserApp* app, const std::string& url, WebKitWebView* related_view = nullptr, bool incognito = false);
void cleanup_browser_app(BrowserApp* app);

// browser_ui.cpp
void toggle_find_bar(BrowserApp* app);
void close_find_bar(BrowserApp* app);
void find_in_current_tab(BrowserApp* app, bool forward);
void toggle_command_palette(BrowserApp* app);
void close_command_palette(BrowserApp* app);
void toggle_settings_drawer(BrowserApp* app);
void show_save_login_prompt(BrowserApp* app, const std::string& origin, const std::string& user, const std::string& pass);
void show_choose_profile_prompt(BrowserApp* app, const std::string& origin, const std::vector<LoginCredential>& logins);
void hide_login_prompt(BrowserApp* app);
void build_browser_window(BrowserApp* app);

// browser_extra_pages.cpp
std::string render_info_sasy_page(BrowserApp* app, const std::string& uri);
void trigger_element_zapper(BrowserApp* app);
