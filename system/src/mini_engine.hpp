#pragma once

#include <gtk/gtk.h>
#include <libsoup/soup.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct MiniFormData;

struct MiniView {
    GtkWidget* outer_box = nullptr;
    GtkWidget* top_bar = nullptr;
    GtkWidget* top_label = nullptr;
    GtkWidget* spa_bar = nullptr;
    GtkWidget* scroll = nullptr;
    GtkWidget* text_view = nullptr;
    GtkTextBuffer* buffer = nullptr;
    GtkCssProvider* css = nullptr;

    std::string current_url;
    std::string current_title = "New Tab";
    std::vector<std::string> history;
    int hist_idx = -1;
    int zoom_pct = 100;
    bool light_theme = false;
    bool block_images = false;
    bool loading = false;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    GCancellable* cancellable = nullptr;
    std::vector<GCancellable*> img_cancellables;
    std::vector<MiniFormData*> forms;

    std::function<void(const std::string& url, const std::string& title)> on_navigated;
    std::function<void(bool loading)> on_loading;
    std::function<void(const std::string& url)> on_open_webkit;
    std::function<void(const std::string& url)> on_open_new_tab;
    std::function<void(const std::string& url)> on_download;
};

MiniView* mini_view_create(bool light_theme, bool block_images, int zoom_pct);
void mini_view_destroy(MiniView* mv);
void mini_view_set_theme(MiniView* mv, bool light_theme);
void mini_view_set_zoom(MiniView* mv, int zoom_pct);
void mini_view_load_uri(MiniView* mv, const std::string& url, bool push_history = true);
void mini_view_reload(MiniView* mv);
void mini_view_stop(MiniView* mv);
bool mini_view_can_go_back(const MiniView* mv);
bool mini_view_can_go_forward(const MiniView* mv);
void mini_view_go_back(MiniView* mv);
void mini_view_go_forward(MiniView* mv);
void mini_view_find(MiniView* mv, const std::string& text, bool forward);
void mini_view_clear_find(MiniView* mv);
