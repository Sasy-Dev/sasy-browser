#include "mini_engine_internal.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

static constexpr const char* kMiniUA =
    "Mozilla/5.0 (X11; Linux x86_64) Sasy-Browser-Mini/1.0 (Desktop LowRAM)";

SoupSession* get_mini_session(bool incognito) {
    static SoupSession* normal_sess = nullptr;
    static SoupSession* priv_sess = nullptr;
    SoupSession*& s = incognito ? priv_sess : normal_sess;
    if (!s) {
        s = soup_session_new();
        soup_session_set_user_agent(s, kMiniUA);
        soup_session_set_timeout(s, 10);
    }
    return s;
}

std::string ensure_utf8(const std::string& raw) {
    if (g_utf8_validate(raw.c_str(), static_cast<gssize>(raw.size()), nullptr)) return raw;
    gchar* valid = g_utf8_make_valid(raw.c_str(), static_cast<gssize>(raw.size()));
    std::string out = valid ? valid : "";
    g_free(valid);
    return out;
}

std::string resolve_url(const std::string& base, const std::string& ref) {
    std::string r = trim(ref);
    if (r.empty()) return "";
    if (starts_with(r, "sasy://") || starts_with(r, "http://") || starts_with(r, "https://")) return r;
    std::string low = to_lower(r);
    if (starts_with(low, "javascript:") || starts_with(low, "mailto:") ||
        starts_with(low, "data:") || starts_with(r, "#")) return "";
    if (starts_with(r, "//")) return "https:" + r;
    GError* err = nullptr;
    gchar* resolved = g_uri_resolve_relative(base.c_str(), r.c_str(), G_URI_FLAGS_NONE, &err);
    if (err) { g_error_free(err); return ""; }
    std::string out = resolved ? resolved : "";
    g_free(resolved);
    return out;
}

std::string get_tag_attr(const std::string& tag_body, const std::string& attr_name) {
    std::string low = to_lower(tag_body);
    std::string needle = to_lower(attr_name);
    size_t pos = 0;
    while ((pos = low.find(needle, pos)) != std::string::npos) {
        bool valid_start = (pos == 0 || std::isspace(static_cast<unsigned char>(low[pos - 1])));
        size_t after = pos + needle.size();
        while (after < low.size() && std::isspace(static_cast<unsigned char>(low[after]))) after++;
        if (valid_start && after < low.size() && low[after] == '=') {
            after++;
            while (after < low.size() && std::isspace(static_cast<unsigned char>(low[after]))) after++;
            if (after >= tag_body.size()) return "";
            char q = tag_body[after];
            if (q == '"' || q == '\'') {
                size_t end = tag_body.find(q, after + 1);
                if (end == std::string::npos) return "";
                return html_unescape(tag_body.substr(after + 1, end - after - 1));
            }
            size_t end = tag_body.find_first_of(" \t\r\n/>", after);
            return html_unescape(tag_body.substr(after, end == std::string::npos ? std::string::npos : end - after));
        }
        pos += needle.size();
    }
    return "";
}

bool has_bool_attr(const std::string& tag_body, const std::string& attr_name) {
    std::string low = to_lower(tag_body);
    std::string needle = to_lower(attr_name);
    size_t pos = 0;
    while ((pos = low.find(needle, pos)) != std::string::npos) {
        bool ls = (pos == 0 || std::isspace(static_cast<unsigned char>(low[pos - 1])));
        size_t after = pos + needle.size();
        bool rs = (after >= low.size() || std::isspace(static_cast<unsigned char>(low[after])) || low[after] == '=');
        if (ls && rs) return true;
        pos = after;
    }
    return false;
}

static void setup_base_tags(GtkTextBuffer* buf, bool light_theme) {
    const char* fg = light_theme ? "#111111" : "#f1f3f4";
    const char* muted = light_theme ? "#5f6368" : "#9aa0a6";
    const char* code_bg = light_theme ? "#f1f3f4" : "#1e1f22";

    gtk_text_buffer_create_tag(buf, "h1", "weight", PANGO_WEIGHT_BOLD, "scale", 1.75,
        "pixels-above-lines", 14, "pixels-below-lines", 8, "foreground", fg, nullptr);
    gtk_text_buffer_create_tag(buf, "h2", "weight", PANGO_WEIGHT_BOLD, "scale", 1.35,
        "pixels-above-lines", 12, "pixels-below-lines", 6, "foreground", fg, nullptr);
    gtk_text_buffer_create_tag(buf, "h3", "weight", PANGO_WEIGHT_BOLD, "scale", 1.12,
        "pixels-above-lines", 9, "pixels-below-lines", 4, "foreground", fg, nullptr);
    gtk_text_buffer_create_tag(buf, "bold", "weight", PANGO_WEIGHT_BOLD, "foreground", fg, nullptr);
    gtk_text_buffer_create_tag(buf, "italic", "style", PANGO_STYLE_ITALIC, "foreground", fg, nullptr);
    gtk_text_buffer_create_tag(buf, "mono", "family", "monospace", "background", code_bg, "foreground", fg, nullptr);
    gtk_text_buffer_create_tag(buf, "muted", "scale", 0.9, "foreground", muted, nullptr);
    gtk_text_buffer_create_tag(buf, "quote", "left-margin", 30, "style", PANGO_STYLE_ITALIC, "foreground", muted, nullptr);
    gtk_text_buffer_create_tag(buf, "find_match", "background", "#facc15", "foreground", "#000000", nullptr);
    gtk_text_buffer_create_tag(buf, "find_current", "background", "#fb923c", "foreground", "#000000", nullptr);
}

static void clear_forms(MiniView* mv) {
    for (MiniFormState* f : mv->forms) delete f;
    mv->forms.clear();
}

void mini_clear_buffer(MiniView* mv) {
    if (!mv || !mv->text_view) return;
    clear_forms(mv);
    mv->last_find_query.clear();
    mv->find_match_index = -1;
    GtkTextBuffer* fresh = gtk_text_buffer_new(nullptr);
    setup_base_tags(fresh, mv->light_theme);
    gtk_text_view_set_buffer(GTK_TEXT_VIEW(mv->text_view), fresh);
    gtk_text_view_set_justification(GTK_TEXT_VIEW(mv->text_view), GTK_JUSTIFY_LEFT);
    mv->buffer = fresh;
    g_object_unref(fresh);
}

void mini_set_theme(MiniView* mv, bool light_theme) {
    if (!mv) return;
    mv->light_theme = light_theme;
    if (mv->text_view) gtk_style_context_add_class(gtk_widget_get_style_context(mv->text_view), "mini-view");
}

void mini_set_zoom(MiniView* mv, int zoom_pct) {
    if (!mv || !mv->zoom_provider) return;
    mv->zoom_pct = std::clamp(zoom_pct, 60, 220);
    int px = std::clamp(static_cast<int>(14.0 * mv->zoom_pct / 100.0 + 0.5), 9, 32);
    std::string css = "textview.mini-view, textview.mini-view text { font-size: " + std::to_string(px) + "px; }";
    gtk_css_provider_load_from_data(mv->zoom_provider, css.c_str(), -1, nullptr);
}

void mini_set_title(MiniView* mv, const std::string& title) {
    if (mv) mv->title = title.empty() ? "New Tab" : title;
}

void mini_append_text(MiniView* mv, const std::string& text, const std::string& tag_name) {
    if (!mv || !mv->buffer || text.empty()) return;
    std::string safe = ensure_utf8(text);
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(mv->buffer, &end);
    if (tag_name.empty()) gtk_text_buffer_insert(mv->buffer, &end, safe.c_str(), static_cast<gint>(safe.size()));
    else gtk_text_buffer_insert_with_tags_by_name(mv->buffer, &end, safe.c_str(), static_cast<gint>(safe.size()), tag_name.c_str(), nullptr);
}

void mini_append_inline_styled(MiniView* mv, const std::string& text,
                               const std::string& base_tag, const std::string& inline_css) {
    if (inline_css.empty()) { mini_append_text(mv, text, base_tag); return; }
    GtkTextTag* custom = gtk_text_buffer_create_tag(mv->buffer, nullptr, nullptr);
    bool applied = false;
    std::stringstream ss(inline_css);
    std::string decl;
    while (std::getline(ss, decl, ';')) {
        size_t col = decl.find(':');
        if (col == std::string::npos) continue;
        std::string prop = to_lower(trim(decl.substr(0, col)));
        std::string val = trim(decl.substr(col + 1));
        if (val.empty()) continue;
        if (prop == "color") {
            GdkRGBA rgba{};
            if (gdk_rgba_parse(&rgba, val.c_str())) { g_object_set(custom, "foreground-rgba", &rgba, nullptr); applied = true; }
        } else if (prop == "background-color" || prop == "background") {
            GdkRGBA rgba{};
            if (gdk_rgba_parse(&rgba, val.c_str())) { g_object_set(custom, "background-rgba", &rgba, nullptr); applied = true; }
        } else if (prop == "font-weight" && (to_lower(val) == "bold" || std::atoi(val.c_str()) >= 600)) {
            g_object_set(custom, "weight", PANGO_WEIGHT_BOLD, nullptr); applied = true;
        } else if (prop == "font-style" && to_lower(val) == "italic") {
            g_object_set(custom, "style", PANGO_STYLE_ITALIC, nullptr); applied = true;
        } else if (prop == "text-decoration" && to_lower(val).find("underline") != std::string::npos) {
            g_object_set(custom, "underline", PANGO_UNDERLINE_SINGLE, nullptr); applied = true;
        }
    }
    if (!applied) { mini_append_text(mv, text, base_tag); return; }
    std::string safe = ensure_utf8(text);
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(mv->buffer, &end);
    if (base_tag.empty()) gtk_text_buffer_insert_with_tags(mv->buffer, &end, safe.c_str(), static_cast<gint>(safe.size()), custom, nullptr);
    else {
        GtkTextTag* bt = gtk_text_tag_table_lookup(gtk_text_buffer_get_tag_table(mv->buffer), base_tag.c_str());
        if (bt) gtk_text_buffer_insert_with_tags(mv->buffer, &end, safe.c_str(), static_cast<gint>(safe.size()), bt, custom, nullptr);
        else gtk_text_buffer_insert_with_tags(mv->buffer, &end, safe.c_str(), static_cast<gint>(safe.size()), custom, nullptr);
    }
}

void mini_append_link(MiniView* mv, const std::string& label, const std::string& href) {
    if (!mv || !mv->buffer || label.empty()) return;
    if (href.empty()) { mini_append_text(mv, label); return; }
    const char* color = mv->light_theme ? "#1a73e8" : "#8ab4f8";
    GtkTextTag* tag = gtk_text_buffer_create_tag(
        mv->buffer, nullptr, "underline", PANGO_UNDERLINE_SINGLE, "foreground", color, nullptr);
    g_object_set_data_full(G_OBJECT(tag), "href", g_strdup(href.c_str()), g_free);
    std::string safe = ensure_utf8(label);
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(mv->buffer, &end);
    gtk_text_buffer_insert_with_tags(mv->buffer, &end, safe.c_str(), static_cast<gint>(safe.size()), tag, nullptr);
}

void insert_widget_at_end(MiniView* mv, GtkWidget* w) {
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(mv->buffer, &end);
    GtkTextChildAnchor* anchor = gtk_text_buffer_create_child_anchor(mv->buffer, &end);
    gtk_text_view_add_child_at_anchor(GTK_TEXT_VIEW(mv->text_view), w, anchor);
    gtk_widget_show_all(w);
}

struct InlineSearchData { GtkWidget* entry = nullptr; std::function<void(const std::string&)> on_submit; };
static void on_inline_search_submit(GtkWidget*, gpointer d) {
    auto* data = static_cast<InlineSearchData*>(d);
    if (data && data->entry && data->on_submit) data->on_submit(trim(gtk_entry_get_text(GTK_ENTRY(data->entry))));
}
static void on_inline_search_destroy(GtkWidget*, gpointer d) { delete static_cast<InlineSearchData*>(d); }

void mini_append_search_bar(MiniView* mv, const std::string& initial_query, const std::string& placeholder,
                            std::function<void(const std::string& query)> on_submit) {
    if (!mv || !mv->buffer || !mv->text_view) return;
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* entry = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry), 38);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), placeholder.c_str());
    gtk_entry_set_text(GTK_ENTRY(entry), initial_query.c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(entry), "omnibox");
    GtkWidget* btn = gtk_button_new_with_label("Search");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "accent-btn");
    gtk_box_pack_start(GTK_BOX(box), entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), btn, FALSE, FALSE, 0);

    auto* data = new InlineSearchData{entry, std::move(on_submit)};
    g_signal_connect(entry, "activate", G_CALLBACK(on_inline_search_submit), data);
    g_signal_connect(btn, "clicked", G_CALLBACK(on_inline_search_submit), data);
    g_signal_connect(box, "destroy", G_CALLBACK(on_inline_search_destroy), data);
    insert_widget_at_end(mv, box);
}

static std::string find_href_at_coords(GtkTextView* tv, gdouble wx, gdouble wy) {
    gint bx = 0, by = 0;
    gtk_text_view_window_to_buffer_coords(
        tv, GTK_TEXT_WINDOW_WIDGET, static_cast<gint>(wx), static_cast<gint>(wy), &bx, &by);
    GtkTextIter iter;
    if (!gtk_text_view_get_iter_at_location(tv, &iter, bx, by)) return "";
    GSList* tags = gtk_text_iter_get_tags(&iter);
    std::string found;
    for (GSList* l = tags; l != nullptr; l = l->next) {
        const char* href = static_cast<const char*>(g_object_get_data(G_OBJECT(l->data), "href"));
        if (href && *href) { found = href; break; }
    }
    g_slist_free(tags);
    return found;
}

static gboolean on_mini_button_press(GtkWidget* widget, GdkEventButton* event, gpointer user_data) {
    auto* mv = static_cast<MiniView*>(user_data);
    if (event->button == 3) mv->last_right_href = find_href_at_coords(GTK_TEXT_VIEW(widget), event->x, event->y);
    return FALSE;
}

static gboolean on_mini_button_release(GtkWidget* widget, GdkEventButton* event, gpointer user_data) {
    auto* mv = static_cast<MiniView*>(user_data);
    if (event->button != 1 || !mv->buffer || gtk_text_buffer_get_has_selection(mv->buffer)) return FALSE;
    std::string href = find_href_at_coords(GTK_TEXT_VIEW(widget), event->x, event->y);
    if (!href.empty()) {
        if (mv->callbacks.on_link_clicked) mv->callbacks.on_link_clicked(href);
        else mini_load_url(mv, href, true);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_mini_motion(GtkWidget* widget, GdkEventMotion* event, gpointer) {
    auto* tv = GTK_TEXT_VIEW(widget);
    GdkWindow* win = gtk_text_view_get_window(tv, GTK_TEXT_WINDOW_TEXT);
    if (!win) return FALSE;
    std::string href = find_href_at_coords(tv, event->x, event->y);
    GdkCursor* cursor = gdk_cursor_new_from_name(gtk_widget_get_display(widget), href.empty() ? "text" : "pointer");
    gdk_window_set_cursor(win, cursor);
    if (cursor) g_object_unref(cursor);
    return FALSE;
}

static void on_ctx_new_tab(GtkMenuItem*, gpointer d) {
    auto* mv = static_cast<MiniView*>(d);
    if (mv->callbacks.on_open_new_tab && !mv->last_right_href.empty()) mv->callbacks.on_open_new_tab(mv->last_right_href);
}
static void on_ctx_dl(GtkMenuItem*, gpointer d) {
    auto* mv = static_cast<MiniView*>(d);
    if (mv->callbacks.on_download_link && !mv->last_right_href.empty()) mv->callbacks.on_download_link(mv->last_right_href);
}
static void on_ctx_copy(GtkMenuItem*, gpointer d) {
    auto* mv = static_cast<MiniView*>(d);
    const std::string& u = mv->last_right_href.empty() ? mv->url : mv->last_right_href;
    if (!u.empty()) gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), u.c_str(), -1);
}
static void on_ctx_webkit(GtkMenuItem*, gpointer d) {
    auto* mv = static_cast<MiniView*>(d);
    if (mv->callbacks.on_link_clicked) mv->callbacks.on_link_clicked("sasy://action/open-webkit");
}
static void on_ctx_bm(GtkMenuItem*, gpointer d) { auto* mv = static_cast<MiniView*>(d); if (mv->callbacks.on_toggle_bookmark) mv->callbacks.on_toggle_bookmark(); }
static void on_ctx_find(GtkMenuItem*, gpointer d) { auto* mv = static_cast<MiniView*>(d); if (mv->callbacks.on_open_find) mv->callbacks.on_open_find(); }
static void on_ctx_reload(GtkMenuItem*, gpointer d) { mini_reload(static_cast<MiniView*>(d)); }

static void on_mini_populate_popup(GtkTextView*, GtkWidget* popup, gpointer user_data) {
    auto* mv = static_cast<MiniView*>(user_data);
    if (!GTK_IS_MENU(popup)) return;
    GtkMenuShell* menu = GTK_MENU_SHELL(popup);
    auto add_item = [&](const char* label, GCallback cb) {
        GtkWidget* it = gtk_menu_item_new_with_label(label);
        g_signal_connect(it, "activate", cb, mv);
        gtk_menu_shell_append(menu, it);
        gtk_widget_show(it);
    };
    GtkWidget* sep = gtk_separator_menu_item_new();
    gtk_menu_shell_append(menu, sep); gtk_widget_show(sep);
    if (!mv->last_right_href.empty()) {
        add_item("Open Link in New Tab", G_CALLBACK(on_ctx_new_tab));
        add_item("Download Link", G_CALLBACK(on_ctx_dl));
        add_item("Copy Link Address", G_CALLBACK(on_ctx_copy));
    } else add_item("Copy Page Address", G_CALLBACK(on_ctx_copy));
    add_item("Bookmark This Page", G_CALLBACK(on_ctx_bm));
    add_item("Find in Page (Ctrl+F)", G_CALLBACK(on_ctx_find));
    add_item("Reload Page", G_CALLBACK(on_ctx_reload));
    add_item("Open Page in WebKit", G_CALLBACK(on_ctx_webkit));
}

struct MiniFetchCtx { MiniView* view = nullptr; GCancellable* cancellable = nullptr; SoupMessage* msg = nullptr; std::string url; };

static void on_mini_fetch_finished(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<MiniFetchCtx*>(user_data);
    GError* err = nullptr;
    GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
    if (err) {
        bool cancelled = g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED);
        std::string err_msg = err->message ? err->message : "Network error";
        g_error_free(err);
        if (ctx->msg) g_object_unref(ctx->msg);
        if (ctx->cancellable) g_object_unref(ctx->cancellable);
        if (!cancelled && ctx->view) {
            MiniView* mv = ctx->view; mv->loading = false;
            if (mv->cancellable) { g_object_unref(mv->cancellable); mv->cancellable = nullptr; }
            mini_clear_buffer(mv);
            mini_append_text(mv, "Failed to load page\n", "h2");
            mini_append_text(mv, ctx->url + "\n\n" + err_msg + "\n\n", "muted");
            mini_append_link(mv, "Retry", ctx->url);
            mini_append_text(mv, "   |   ");
            mini_append_link(mv, "Open in WebKit", "sasy://action/open-webkit");
            if (mv->callbacks.on_state_changed) mv->callbacks.on_state_changed(mv->url, mv->title, false);
        }
        delete ctx; return;
    }

    MiniView* mv = ctx->view; mv->loading = false;
    guint status = ctx->msg ? soup_message_get_status(ctx->msg) : 0;
    const SoupMessageHeaders* hdrs = ctx->msg ? soup_message_get_response_headers(ctx->msg) : nullptr;
    const char* ctype = hdrs ? soup_message_headers_get_content_type(const_cast<SoupMessageHeaders*>(hdrs), nullptr) : nullptr;
    std::string content_type = ctype ? to_lower(ctype) : "";
    GUri* final_uri = ctx->msg ? soup_message_get_uri(ctx->msg) : nullptr;
    gchar* final_str = final_uri ? g_uri_to_string(final_uri) : nullptr;
    std::string final_url = final_str ? final_str : ctx->url;
    g_free(final_str); mv->url = final_url;

    std::string body;
    if (bytes) {
        gsize sz = 0;
        const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &sz));
        if (data && sz > 0) body.assign(data, std::min<size_t>(sz, 2 * 1024 * 1024));
        g_bytes_unref(bytes);
    }
    if (ctx->msg) g_object_unref(ctx->msg);
    if (ctx->cancellable) g_object_unref(ctx->cancellable);
    delete ctx;

    if (status >= 400 || body.empty()) {
        mini_clear_buffer(mv);
        mini_append_text(mv, "HTTP " + std::to_string(status) + "\n", "h2");
        mini_append_text(mv, final_url + "\n\n", "muted");
        mini_append_link(mv, "Retry", final_url); mini_append_text(mv, "   |   ");
        mini_append_link(mv, "Open in WebKit", "sasy://action/open-webkit");
        mv->title = "HTTP " + std::to_string(status);
        if (mv->callbacks.on_state_changed) mv->callbacks.on_state_changed(mv->url, mv->title, false);
        return;
    }

    std::string page_title, snippet;
    if (content_type.find("text/plain") != std::string::npos) {
        mini_clear_buffer(mv);
        mini_append_text(mv, "[MiniEngine Plain Text]  " + final_url + "\n\n", "muted");
        mini_append_text(mv, body, "mono");
        page_title = final_url; snippet = body.substr(0, 260);
    } else render_html_into_mini(mv, final_url, body, page_title, snippet);

    mv->title = page_title;
    if (mv->callbacks.on_page_loaded) mv->callbacks.on_page_loaded(mv->url, mv->title, snippet);
    if (mv->callbacks.on_state_changed) mv->callbacks.on_state_changed(mv->url, mv->title, false);
}

MiniView* mini_view_create(bool light_theme, int zoom_pct, bool load_images, bool incognito, MiniCallbacks callbacks) {
    auto* mv = new MiniView();
    mv->light_theme = light_theme; mv->load_images = load_images; mv->incognito = incognito;
    mv->zoom_pct = std::clamp(zoom_pct, 60, 220); mv->callbacks = std::move(callbacks);
    mv->scroller = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(mv->scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

    mv->text_view = gtk_text_view_new();
    gtk_widget_set_direction(mv->text_view, GTK_TEXT_DIR_LTR);
    gtk_text_view_set_justification(GTK_TEXT_VIEW(mv->text_view), GTK_JUSTIFY_LEFT);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(mv->text_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(mv->text_view), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(mv->text_view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(mv->text_view), 28);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(mv->text_view), 28);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(mv->text_view), 18);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(mv->text_view), 28);
    gtk_text_view_set_pixels_below_lines(GTK_TEXT_VIEW(mv->text_view), 2);
    gtk_widget_add_events(mv->text_view, GDK_POINTER_MOTION_MASK | GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);

    mv->zoom_provider = gtk_css_provider_new();
    gtk_style_context_add_provider(gtk_widget_get_style_context(mv->text_view),
                                   GTK_STYLE_PROVIDER(mv->zoom_provider), GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_signal_connect(mv->text_view, "button-press-event", G_CALLBACK(on_mini_button_press), mv);
    g_signal_connect(mv->text_view, "button-release-event", G_CALLBACK(on_mini_button_release), mv);
    g_signal_connect(mv->text_view, "motion-notify-event", G_CALLBACK(on_mini_motion), mv);
    g_signal_connect(mv->text_view, "populate-popup", G_CALLBACK(on_mini_populate_popup), mv);
    mini_set_theme(mv, light_theme); mini_set_zoom(mv, mv->zoom_pct); mini_clear_buffer(mv);
    gtk_container_add(GTK_CONTAINER(mv->scroller), mv->text_view);
    gtk_widget_show_all(mv->scroller);
    return mv;
}

void mini_stop(MiniView* mv) {
    if (!mv) return;
    if (mv->cancellable) { g_cancellable_cancel(mv->cancellable); g_object_unref(mv->cancellable); mv->cancellable = nullptr; }
    if (mv->loading) { mv->loading = false; if (mv->callbacks.on_state_changed) mv->callbacks.on_state_changed(mv->url, mv->title, false); }
}

void mini_view_destroy(MiniView* mv) {
    if (!mv) return;
    mini_stop(mv); clear_forms(mv);
    if (mv->zoom_provider) { g_object_unref(mv->zoom_provider); mv->zoom_provider = nullptr; }
    if (mv->scroller) { gtk_widget_destroy(mv->scroller); mv->scroller = nullptr; }
    delete mv;
}

static void start_mini_request(MiniView* mv, const std::string& url, const std::string& post_body, bool is_post) {
    mini_clear_buffer(mv);
    mini_append_text(mv, "Loading in MiniEngine...\n", "h3");
    mini_append_text(mv, url, "muted");
    mv->title = "Loading..."; mv->loading = true;
    if (mv->callbacks.on_state_changed) mv->callbacks.on_state_changed(mv->url, mv->title, true);

    auto* ctx = new MiniFetchCtx();
    ctx->view = mv; ctx->url = url; ctx->cancellable = g_cancellable_new();
    mv->cancellable = G_CANCELLABLE(g_object_ref(ctx->cancellable));
    ctx->msg = soup_message_new(is_post ? "POST" : "GET", url.c_str());
    if (!ctx->msg) {
        g_object_unref(ctx->cancellable); g_object_unref(mv->cancellable); mv->cancellable = nullptr;
        mv->loading = false; delete ctx; mini_clear_buffer(mv); mini_append_text(mv, "Invalid URL: " + url, "h3");
        if (mv->callbacks.on_state_changed) mv->callbacks.on_state_changed(mv->url, mv->title, false);
        return;
    }
    if (is_post) {
        GBytes* body = g_bytes_new(post_body.data(), post_body.size());
        soup_message_set_request_body_from_bytes(ctx->msg, "application/x-www-form-urlencoded", body);
        g_bytes_unref(body);
    }
    soup_session_send_and_read_async(
        get_mini_session(mv->incognito), ctx->msg, G_PRIORITY_DEFAULT, ctx->cancellable, on_mini_fetch_finished, ctx);
}

void mini_load_url(MiniView* mv, const std::string& url, bool push_history) {
    if (!mv || url.empty()) return;
    mini_stop(mv); mv->url = url;
    if (push_history) {
        if (mv->history_index + 1 < static_cast<int>(mv->history.size())) mv->history.resize(static_cast<size_t>(mv->history_index + 1));
        if (mv->history.empty() || mv->history.back() != url) { mv->history.push_back(url); mv->history_index = static_cast<int>(mv->history.size()) - 1; }
    }
    if (starts_with(url, "sasy://") && mv->callbacks.on_render_internal && mv->callbacks.on_render_internal(url)) {
        if (mv->callbacks.on_state_changed) mv->callbacks.on_state_changed(mv->url, mv->title, false);
        return;
    }
    start_mini_request(mv, url, "", false);
}

void mini_post_url(MiniView* mv, const std::string& url, const std::string& form_body) {
    if (!mv || url.empty()) return;
    mini_stop(mv); mv->url = url; start_mini_request(mv, url, form_body, true);
}

void mini_reload(MiniView* mv) { if (mv && !mv->url.empty()) mini_load_url(mv, mv->url, false); }
bool mini_can_go_back(const MiniView* mv) { return mv && mv->history_index > 0; }
bool mini_can_go_forward(const MiniView* mv) { return mv && mv->history_index >= 0 && mv->history_index + 1 < static_cast<int>(mv->history.size()); }
void mini_go_back(MiniView* mv) { if (mini_can_go_back(mv)) { mv->history_index--; mini_load_url(mv, mv->history[static_cast<size_t>(mv->history_index)], false); } }
void mini_go_forward(MiniView* mv) { if (mini_can_go_forward(mv)) { mv->history_index++; mini_load_url(mv, mv->history[static_cast<size_t>(mv->history_index)], false); } }

void mini_clear_find(MiniView* mv) {
    if (!mv || !mv->buffer) return;
    GtkTextIter s, e; gtk_text_buffer_get_bounds(mv->buffer, &s, &e);
    gtk_text_buffer_remove_tag_by_name(mv->buffer, "find_match", &s, &e);
    gtk_text_buffer_remove_tag_by_name(mv->buffer, "find_current", &s, &e);
    mv->last_find_query.clear(); mv->find_match_index = -1;
}

int mini_find(MiniView* mv, const std::string& raw_query, bool forward) {
    if (!mv || !mv->buffer) return 0;
    std::string q = trim(raw_query);
    if (q.empty()) { mini_clear_find(mv); return 0; }
    GtkTextIter s, e; gtk_text_buffer_get_bounds(mv->buffer, &s, &e);
    gtk_text_buffer_remove_tag_by_name(mv->buffer, "find_match", &s, &e);
    gtk_text_buffer_remove_tag_by_name(mv->buffer, "find_current", &s, &e);

    std::vector<std::pair<gint, gint>> matches;
    GtkTextIter cur = s, ms, me;
    while (gtk_text_iter_forward_search(&cur, q.c_str(), GTK_TEXT_SEARCH_CASE_INSENSITIVE, &ms, &me, nullptr)) {
        gtk_text_buffer_apply_tag_by_name(mv->buffer, "find_match", &ms, &me);
        matches.push_back({gtk_text_iter_get_offset(&ms), gtk_text_iter_get_offset(&me)});
        cur = me;
    }
    if (matches.empty()) { mv->last_find_query = q; mv->find_match_index = -1; return 0; }
    if (mv->last_find_query != q) { mv->last_find_query = q; mv->find_match_index = forward ? 0 : static_cast<int>(matches.size()) - 1; }
    else { int n = static_cast<int>(matches.size()); mv->find_match_index = forward ? ((mv->find_match_index + 1) % n) : ((mv->find_match_index - 1 + n) % n); }
    auto span = matches[static_cast<size_t>(mv->find_match_index)];
    gtk_text_buffer_get_iter_at_offset(mv->buffer, &ms, span.first);
    gtk_text_buffer_get_iter_at_offset(mv->buffer, &me, span.second);
    gtk_text_buffer_apply_tag_by_name(mv->buffer, "find_current", &ms, &me);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(mv->text_view), &ms, 0.15, FALSE, 0.0, 0.0);
    return static_cast<int>(matches.size());
}
