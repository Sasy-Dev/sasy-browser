#pragma once

#include <gtk/gtk.h>
#include <functional>
#include <string>
#include <vector>

struct MiniFormField {
    std::string name;
    std::string fixed_value;
    std::string type;
    GtkWidget* widget = nullptr;
};

struct MiniFormState {
    std::string action;
    std::string method = "GET";
    std::vector<MiniFormField> fields;
};

struct MiniCallbacks {
    std::function<void(const std::string& url, const std::string& title, bool loading)> on_state_changed;
    std::function<void(const std::string& url)> on_link_clicked;
    std::function<void(const std::string& url)> on_open_new_tab;
    std::function<void(const std::string& url)> on_download_link;
    std::function<void(const std::string& url, const std::string& title, const std::string& snippet)> on_page_loaded;
    std::function<bool(const std::string& uri)> on_render_internal;
    std::function<bool(const std::string& url, std::string& out_user, std::string& out_pass)> on_get_login;
    std::function<void()> on_toggle_bookmark;
    std::function<void()> on_open_find;
};

struct MiniView {
    GtkWidget* scroller = nullptr;
    GtkWidget* text_view = nullptr;
    GtkTextBuffer* buffer = nullptr;
    GtkCssProvider* zoom_provider = nullptr;
    GCancellable* cancellable = nullptr;
    MiniCallbacks callbacks;
    std::vector<MiniFormState*> forms;
    std::string url;
    std::string title = "New Tab";
    std::string last_right_href;
    std::string last_sel_text;
    std::string last_find_query;
    std::vector<std::string> history;
    int history_index = -1;
    int find_match_index = -1;
    int zoom_pct = 100;
    bool light_theme = false;
    bool load_images = true;
    bool incognito = false;
    bool loading = false;
};

MiniView* mini_view_create(bool light_theme, int zoom_pct, bool load_images, bool incognito, MiniCallbacks callbacks);
void mini_view_destroy(MiniView* mv);

void mini_set_theme(MiniView* mv, bool light_theme);
void mini_set_zoom(MiniView* mv, int zoom_pct);
void mini_clear_buffer(MiniView* mv);
void mini_append_text(MiniView* mv, const std::string& text, const std::string& tag_name = "");
void mini_append_link(MiniView* mv, const std::string& label, const std::string& href);
void mini_append_search_bar(MiniView* mv,
                            const std::string& initial_query,
                            const std::string& placeholder,
                            std::function<void(const std::string& query)> on_submit);
void insert_widget_at_end(MiniView* mv, GtkWidget* w);
void mini_set_title(MiniView* mv, const std::string& title);

void mini_load_url(MiniView* mv, const std::string& url, bool push_history = true);
void mini_post_url(MiniView* mv, const std::string& url, const std::string& form_body);
void mini_stop(MiniView* mv);
void mini_reload(MiniView* mv);
bool mini_can_go_back(const MiniView* mv);
bool mini_can_go_forward(const MiniView* mv);
void mini_go_back(MiniView* mv);
void mini_go_forward(MiniView* mv);

int mini_find(MiniView* mv, const std::string& query, bool forward = true);
void mini_clear_find(MiniView* mv);
