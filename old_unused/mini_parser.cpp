#include "mini_engine_internal.hpp"
#include "mini_css.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cctype>

static constexpr int kMaxInlineImages = 12;

struct MiniImgCtx {
    GtkWidget* img_widget = nullptr;
    GCancellable* cancellable = nullptr;
    SoupMessage* msg = nullptr;
};

static void on_img_size_prepared(GdkPixbufLoader* loader, gint w, gint h, gpointer) {
    if (w > 640 && h > 0) gdk_pixbuf_loader_set_size(loader, 640, std::max(1, (h * 640) / w));
}

static void on_mini_img_finished(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<MiniImgCtx*>(user_data);
    GError* err = nullptr;
    GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
    if (err) {
        g_error_free(err);
    } else if (bytes) {
        gsize sz = 0;
        const guchar* data = static_cast<const guchar*>(g_bytes_get_data(bytes, &sz));
        if (data && sz > 0 && sz <= 2 * 1024 * 1024 && ctx->img_widget &&
            (!ctx->msg || soup_message_get_status(ctx->msg) < 400)) {
            GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
            g_signal_connect(loader, "size-prepared", G_CALLBACK(on_img_size_prepared), nullptr);
            if (gdk_pixbuf_loader_write(loader, data, sz, nullptr) &&
                gdk_pixbuf_loader_close(loader, nullptr)) {
                GdkPixbuf* pb = gdk_pixbuf_loader_get_pixbuf(loader);
                if (pb) {
                    gtk_image_set_from_pixbuf(GTK_IMAGE(ctx->img_widget), pb);
                    gtk_widget_show(ctx->img_widget);
                }
            }
            g_object_unref(loader);
        }
        g_bytes_unref(bytes);
    }
    if (ctx->img_widget) {
        g_object_remove_weak_pointer(G_OBJECT(ctx->img_widget), reinterpret_cast<gpointer*>(&ctx->img_widget));
    }
    if (ctx->msg) g_object_unref(ctx->msg);
    if (ctx->cancellable) g_object_unref(ctx->cancellable);
    delete ctx;
}

static void append_inline_image(MiniView* mv, const std::string& img_url, const std::string& alt, int& img_count) {
    if (!mv->load_images || img_url.empty() || img_count >= kMaxInlineImages) {
        if (!alt.empty()) mini_append_text(mv, "[" + alt + "] ", "muted");
        return;
    }
    SoupMessage* msg = soup_message_new("GET", img_url.c_str());
    if (!msg) return;
    img_count++;

    GtkWidget* img = gtk_image_new();
    gtk_widget_set_halign(img, GTK_ALIGN_START);
    if (!alt.empty()) gtk_widget_set_tooltip_text(img, alt.c_str());
    insert_widget_at_end(mv, img);

    auto* ctx = new MiniImgCtx();
    ctx->img_widget = img;
    g_object_add_weak_pointer(G_OBJECT(img), reinterpret_cast<gpointer*>(&ctx->img_widget));
    ctx->msg = msg;
    ctx->cancellable = mv->cancellable ? G_CANCELLABLE(g_object_ref(mv->cancellable)) : g_cancellable_new();
    soup_session_send_and_read_async(
        get_mini_session(mv->incognito), msg, G_PRIORITY_LOW, ctx->cancellable, on_mini_img_finished, ctx);
}

struct FormSubmitCtx { MiniView* mv; MiniFormState* form; };

static void on_form_submit_clicked(GtkWidget*, gpointer user_data) {
    auto* ctx = static_cast<FormSubmitCtx*>(user_data);
    if (!ctx || !ctx->mv || !ctx->form) return;
    std::string body;
    for (const auto& f : ctx->form->fields) {
        if (f.name.empty()) continue;
        std::string val = f.fixed_value;
        bool include = true;
        if (f.type == "checkbox") {
            include = f.widget && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(f.widget));
            if (val.empty()) val = "on";
        } else if (f.type == "select" && f.widget) {
            gchar* txt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(f.widget));
            val = txt ? txt : "";
            g_free(txt);
        } else if (f.type == "textarea" && f.widget) {
            GtkTextBuffer* tb = gtk_text_view_get_buffer(GTK_TEXT_VIEW(f.widget));
            GtkTextIter s, e; gtk_text_buffer_get_bounds(tb, &s, &e);
            gchar* txt = gtk_text_buffer_get_text(tb, &s, &e, FALSE);
            val = txt ? txt : "";
            g_free(txt);
        } else if (f.widget && GTK_IS_ENTRY(f.widget)) {
            const gchar* txt = gtk_entry_get_text(GTK_ENTRY(f.widget));
            val = txt ? txt : "";
        }
        if (include) {
            if (!body.empty()) body += '&';
            body += url_encode(f.name) + "=" + url_encode(val);
        }
    }
    if (to_lower(ctx->form->method) == "post") {
        mini_post_url(ctx->mv, ctx->form->action, body);
    } else {
        std::string sep = (ctx->form->action.find('?') == std::string::npos) ? "?" : "&";
        std::string target = body.empty() ? ctx->form->action : (ctx->form->action + sep + body);
        if (ctx->mv->callbacks.on_link_clicked) ctx->mv->callbacks.on_link_clicked(target);
        else mini_load_url(ctx->mv, target, true);
    }
}

static void on_form_submit_destroy(GtkWidget*, gpointer user_data) { delete static_cast<FormSubmitCtx*>(user_data); }

struct TableCell { std::string text; std::string href; bool is_header = false; };
struct FlexCardItem { std::string title; std::string body; std::string href; std::string bg_color; };
struct LinkClickCtx { MiniView* mv; std::string href; };

static void on_widget_link_clicked(GtkButton*, gpointer d) {
    auto* c = static_cast<LinkClickCtx*>(d);
    if (c && c->mv && !c->href.empty()) {
        if (c->mv->callbacks.on_link_clicked) c->mv->callbacks.on_link_clicked(c->href);
        else mini_load_url(c->mv, c->href, true);
    }
}
static void on_widget_link_destroy(GtkWidget*, gpointer d) { delete static_cast<LinkClickCtx*>(d); }

static void insert_table_widget(MiniView* mv, const std::vector<std::vector<TableCell>>& rows) {
    if (rows.empty()) return;
    GtkWidget* frame = gtk_frame_new(nullptr);
    GtkWidget* grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(frame), "mini-table");

    size_t max_r = std::min<size_t>(rows.size(), 40);
    for (size_t r = 0; r < max_r; ++r) {
        size_t max_c = std::min<size_t>(rows[r].size(), 10);
        for (size_t c = 0; c < max_c; ++c) {
            const TableCell& cell = rows[r][c];
            std::string txt = trim(cell.text);
            if (txt.size() > 90) txt = txt.substr(0, 87) + "...";
            if (!cell.href.empty() && !txt.empty()) {
                GtkWidget* btn = gtk_button_new_with_label(txt.c_str());
                gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
                gtk_style_context_add_class(gtk_widget_get_style_context(btn), "icon-btn");
                auto* cl = new LinkClickCtx{mv, cell.href};
                g_signal_connect(btn, "clicked", G_CALLBACK(on_widget_link_clicked), cl);
                g_signal_connect(btn, "destroy", G_CALLBACK(on_widget_link_destroy), cl);
                gtk_grid_attach(GTK_GRID(grid), btn, static_cast<gint>(c), static_cast<gint>(r), 1, 1);
            } else {
                GtkWidget* lbl = gtk_label_new(txt.c_str());
                gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
                gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
                gtk_label_set_max_width_chars(GTK_LABEL(lbl), 32);
                if (cell.is_header) gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "mini-th");
                gtk_grid_attach(GTK_GRID(grid), lbl, static_cast<gint>(c), static_cast<gint>(r), 1, 1);
            }
        }
    }
    gtk_container_add(GTK_CONTAINER(frame), grid);
    insert_widget_at_end(mv, frame);
    mini_append_text(mv, "\n");
}

static void insert_flex_grid_widget(MiniView* mv, const std::vector<FlexCardItem>& items) {
    if (items.empty()) return;
    GtkWidget* flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(flow), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 4);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 10);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 10);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), FALSE);

    size_t cap = std::min<size_t>(items.size(), 24);
    for (size_t i = 0; i < cap; ++i) {
        const FlexCardItem& it = items[i];
        std::string title = trim(it.title);
        std::string body = trim(it.body);
        if (title.empty() && body.empty()) continue;

        GtkWidget* frame = gtk_frame_new(nullptr);
        gtk_style_context_add_class(gtk_widget_get_style_context(frame), "mini-card");
        GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);

        if (!it.href.empty()) {
            std::string btn_lbl = !title.empty() ? title : body;
            if (btn_lbl.size() > 60) btn_lbl = btn_lbl.substr(0, 57) + "...";
            GtkWidget* btn = gtk_button_new_with_label(btn_lbl.c_str());
            gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
            gtk_style_context_add_class(gtk_widget_get_style_context(btn), "icon-btn");
            auto* cl = new LinkClickCtx{mv, it.href};
            g_signal_connect(btn, "clicked", G_CALLBACK(on_widget_link_clicked), cl);
            g_signal_connect(btn, "destroy", G_CALLBACK(on_widget_link_destroy), cl);
            gtk_box_pack_start(GTK_BOX(vbox), btn, FALSE, FALSE, 0);
            if (!title.empty() && !body.empty()) {
                if (body.size() > 140) body = body.substr(0, 137) + "...";
                GtkWidget* bl = gtk_label_new(body.c_str());
                gtk_label_set_xalign(GTK_LABEL(bl), 0.0f);
                gtk_label_set_line_wrap(GTK_LABEL(bl), TRUE);
                gtk_label_set_max_width_chars(GTK_LABEL(bl), 28);
                gtk_box_pack_start(GTK_BOX(vbox), bl, FALSE, FALSE, 0);
            }
        } else {
            std::string full = (!title.empty() && !body.empty()) ? (title + "\n" + body) : (title.empty() ? body : title);
            if (full.size() > 160) full = full.substr(0, 157) + "...";
            GtkWidget* lbl = gtk_label_new(full.c_str());
            gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
            gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
            gtk_label_set_max_width_chars(GTK_LABEL(lbl), 28);
            gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 0);
        }
        gtk_container_add(GTK_CONTAINER(frame), vbox);
        gtk_flow_box_insert(GTK_FLOW_BOX(flow), frame, -1);
    }
    insert_widget_at_end(mv, flow);
    mini_append_text(mv, "\n");
}

static bool is_skip_container_tag(const std::string& tag) {
    return tag == "script" || tag == "svg" || tag == "noscript" || tag == "template" || tag == "datalist";
}

static bool is_void_html_tag(const std::string& tag) {
    return tag == "area" || tag == "base" || tag == "br" || tag == "col" || tag == "embed" ||
           tag == "hr" || tag == "img" || tag == "input" || tag == "link" || tag == "meta" ||
           tag == "param" || tag == "source" || tag == "track" || tag == "wbr";
}

void render_html_into_mini(MiniView* mv, const std::string& base_url, const std::string& raw_html,
                           std::string& out_title, std::string& out_snippet) {
    mini_clear_buffer(mv);
    std::string html = ensure_utf8(raw_html);
    out_title.clear();
    out_snippet.clear();

    MiniCssSheet css_sheet;
    // Reader-First Heuristic Complexity Evaluator
    size_t script_bytes = 0;
    int complex_tags_count = 0;
    size_t total_bytes = html.size();
    bool in_head = false, in_title = false, title_done = false, in_skip = false, in_style = false;
    std::string skip_tag, style_buf;
    int skip_depth = 0;

    std::string hidden_tag;
    int hidden_depth = 0;

    bool in_pre = false, in_quote = false;
    int heading_level = 0, bold_depth = 0, italic_depth = 0, code_depth = 0, img_count = 0;
    std::string active_href, link_buf, pending_text, active_style;

    MiniFormState* cur_form = nullptr;
    GtkWidget* active_select = nullptr;
    bool in_option = false, in_textarea = false, in_button = false;
    std::string option_val, option_label, textarea_name, textarea_buf, button_label;

    int table_depth = 0;
    std::vector<std::vector<TableCell>> table_rows;
    bool in_cell = false, cell_is_header = false;
    std::string cell_text, cell_href;

    int flex_depth = 0;
    std::string flex_root_tag, flex_child_tag;
    int flex_child_depth = 0;
    bool flex_in_heading = false;
    std::vector<FlexCardItem> flex_items;
    FlexCardItem cur_card;

    int trailing_newlines = 2;

    auto active_style_tag = [&]() -> std::string {
        if (heading_level == 1) return "h1";
        if (heading_level == 2) return "h2";
        if (heading_level >= 3) return "h3";
        if (in_pre || code_depth > 0) return "mono";
        if (in_quote) return "quote";
        if (bold_depth > 0) return "bold";
        if (italic_depth > 0) return "italic";
        return "";
    };

    auto ensure_link_space = [&]() {
        if (!active_href.empty() && !link_buf.empty() && !std::isspace(static_cast<unsigned char>(link_buf.back())))
            link_buf.push_back(' ');
    };

    auto flush_text = [&]() {
        if (pending_text.empty()) return;
        std::string decoded = html_unescape(pending_text);
        pending_text.clear();

        if (in_option) { option_label += decoded; return; }
        if (in_textarea) { textarea_buf += decoded; return; }
        if (in_button) { button_label += decoded; return; }
        if (flex_depth > 0) {
            std::string clean = trim(decoded);
            if (!clean.empty() && flex_child_depth > 0) {
                if (flex_in_heading && cur_card.title.empty()) cur_card.title = clean;
                else {
                    if (!cur_card.body.empty()) cur_card.body.push_back(' ');
                    cur_card.body += clean;
                }
            }
            return;
        }
        if (table_depth > 0 && in_cell) { cell_text += decoded; return; }
        if (table_depth > 0) return;

        if (!in_pre) {
            std::string collapsed; collapsed.reserve(decoded.size());
            bool prev_sp = active_href.empty() ? (trailing_newlines > 0) : (!link_buf.empty() && std::isspace(static_cast<unsigned char>(link_buf.back())));
            for (char c : decoded) {
                if (std::isspace(static_cast<unsigned char>(c))) { if (!prev_sp) { collapsed.push_back(' '); prev_sp = true; } }
                else { collapsed.push_back(c); prev_sp = false; }
            }
            decoded = collapsed;
        }
        if (decoded.empty()) return;
        if (!active_href.empty()) { link_buf += decoded; return; }

        if (out_snippet.size() < 260 && heading_level == 0) {
            std::string clean = trim(decoded);
            if (!clean.empty()) { if (!out_snippet.empty()) out_snippet.push_back(' '); out_snippet += clean; if (out_snippet.size() > 260) out_snippet.resize(260); }
        }
        mini_append_inline_styled(mv, decoded, active_style_tag(), active_style);
        trailing_newlines = (!decoded.empty() && decoded.back() == '\n') ? 1 : 0;
    };

    auto flush_link = [&]() {
        if (active_href.empty()) return;
        std::string lbl = trim(link_buf);
        if (!lbl.empty() && table_depth == 0 && flex_depth == 0) { mini_append_link(mv, lbl, active_href); trailing_newlines = 0; }
        active_href.clear(); link_buf.clear();
    };

    auto ensure_newlines = [&](int count) {
        flush_text();
        if (table_depth > 0 || flex_depth > 0) return;
        if (!active_href.empty()) { ensure_link_space(); return; }
        while (trailing_newlines < count) { mini_append_text(mv, "\n"); trailing_newlines++; }
    };

    size_t i = 0;
    while (i < html.size()) {
        if (html[i] != '<') {
            size_t next = html.find('<', i);
            if (next == std::string::npos) next = html.size();
            if (in_style) style_buf += html.substr(i, next - i);
            else if (in_title && !title_done && !in_skip) out_title += html.substr(i, next - i);
            else if (!in_head && !in_skip && hidden_depth == 0) pending_text += html.substr(i, next - i);
            i = next; continue;
        }
        if (html.compare(i, 4, "<!--") == 0) {
            size_t end = html.find("-->", i + 4);
            i = (end == std::string::npos) ? html.size() : (end + 3);
            continue;
        }
        size_t j = i + 1; char quote = 0;
        while (j < html.size()) {
            char c = html[j];
            if (quote) { if (c == quote) quote = 0; }
            else if (c == '"' || c == '\'') quote = c;
            else if (c == '>') break;
            j++;
        }
        if (j >= html.size()) break;
        std::string tag_body = trim(html.substr(i + 1, j - i - 1));
        i = j + 1;
        if (tag_body.empty() || tag_body[0] == '!') continue;

        bool closing = (tag_body[0] == '/');
        size_t ns = closing ? 1 : 0;
        while (ns < tag_body.size() && std::isspace(static_cast<unsigned char>(tag_body[ns]))) ns++;
        size_t ne = ns;
        while (ne < tag_body.size() && (std::isalnum(static_cast<unsigned char>(tag_body[ne])) || tag_body[ne] == '-')) ne++;
        std::string tag = to_lower(tag_body.substr(ns, ne - ns));
        bool self_closing = (!closing && (tag_body.back() == '/' || is_void_html_tag(tag)));

        if (!closing && (tag == "canvas" || tag == "video" || tag == "iframe" || tag == "embed")) complex_tags_count++;
        if (tag == "style") {
            if (!closing && !self_closing) { flush_text(); in_style = true; style_buf.clear(); }
            else if (closing && in_style) { in_style = false; parse_css_stylesheet(style_buf, css_sheet); style_buf.clear(); }
            continue;
        }
        if (in_style) continue;

        if (tag == "head") {
            if (!closing && !self_closing) { flush_text(); in_head = true; }
            else if (closing) { in_head = false; in_title = false; }
            continue;
        }
        if (in_skip) {
            if (tag == skip_tag && !self_closing) {
                if (!closing) skip_depth++;
                else if (--skip_depth <= 0) { in_skip = false; skip_tag.clear(); }
            }
            continue;
        }
        if (tag == "title") {
            if (!closing && !self_closing && in_head && !title_done) in_title = true;
            else if (closing && in_title) { in_title = false; title_done = true; }
            continue;
        }
        if (is_skip_container_tag(tag)) {
            if (!closing && !self_closing) { flush_text(); in_skip = true; skip_tag = tag; skip_depth = 1; }
            continue;
        }
        if (in_head) continue;

        if (hidden_depth > 0) {
            if (tag == hidden_tag && !self_closing) {
                if (!closing) hidden_depth++;
                else if (--hidden_depth <= 0) hidden_tag.clear();
            }
            continue;
        }

        MiniStyleProps computed;
        if (!closing) {
            computed = compute_element_style(css_sheet, tag, get_tag_attr(tag_body, "id"),
                                             get_tag_attr(tag_body, "class"), get_tag_attr(tag_body, "style"));
            if ((computed.hidden || has_bool_attr(tag_body, "hidden")) && !self_closing) {
                flush_text(); hidden_tag = tag; hidden_depth = 1; continue;
            }
        }

        // Flex / Grid container handling
        if (flex_depth > 0) {
            flush_text();
            if (!closing && !self_closing) {
                if (tag == flex_root_tag) flex_depth++;
                if (flex_child_depth == 0) {
                    flex_child_tag = tag; flex_child_depth = 1; cur_card = FlexCardItem{}; cur_card.bg_color = computed.bg_color;
                    if (tag == "a") cur_card.href = resolve_url(base_url, get_tag_attr(tag_body, "href"));
                } else if (tag == flex_child_tag) {
                    flex_child_depth++;
                }
                if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "strong" || tag == "b") flex_in_heading = true;
                if (tag == "a" && cur_card.href.empty()) cur_card.href = resolve_url(base_url, get_tag_attr(tag_body, "href"));
            } else if (closing) {
                if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "strong" || tag == "b") flex_in_heading = false;
                if (flex_child_depth > 0 && tag == flex_child_tag && --flex_child_depth == 0) {
                    if (!cur_card.title.empty() || !cur_card.body.empty()) flex_items.push_back(std::move(cur_card));
                    cur_card = FlexCardItem{}; flex_child_tag.clear();
                }
                if (tag == flex_root_tag && --flex_depth == 0) {
                    insert_flex_grid_widget(mv, flex_items); flex_items.clear(); flex_root_tag.clear(); trailing_newlines = 1;
                }
            }
            continue;
        }
        if (!closing && !self_closing && computed.is_flex_or_grid && !computed.flex_column &&
            table_depth == 0 && !cur_form && (tag == "div" || tag == "section" || tag == "nav" || tag == "ul")) {
            flush_link(); ensure_newlines(1);
            flex_depth = 1; flex_root_tag = tag; flex_child_depth = 0; flex_items.clear();
            continue;
        }

        if (tag == "form") {
            flush_link();
            if (!closing) {
                ensure_newlines(1); cur_form = new MiniFormState();
                std::string act = resolve_url(base_url, get_tag_attr(tag_body, "action"));
                cur_form->action = act.empty() ? base_url : act;
                cur_form->method = (to_lower(trim(get_tag_attr(tag_body, "method"))) == "post") ? "POST" : "GET";
                mv->forms.push_back(cur_form);
            } else { cur_form = nullptr; ensure_newlines(1); }
            continue;
        }
        if (tag == "input" && !closing && cur_form && table_depth == 0) {
            flush_text();
            std::string type = to_lower(trim(get_tag_attr(tag_body, "type"))); if (type.empty()) type = "text";
            std::string name = get_tag_attr(tag_body, "name"), val = get_tag_attr(tag_body, "value"), ph = get_tag_attr(tag_body, "placeholder");
            if (type == "hidden") cur_form->fields.push_back({name, val, "hidden", nullptr});
            else if (type == "submit" || type == "button") {
                GtkWidget* btn = gtk_button_new_with_label((val.empty() ? "Submit" : val).c_str());
                gtk_style_context_add_class(gtk_widget_get_style_context(btn), "accent-btn");
                auto* ctx = new FormSubmitCtx{mv, cur_form};
                g_signal_connect(btn, "clicked", G_CALLBACK(on_form_submit_clicked), ctx);
                g_signal_connect(btn, "destroy", G_CALLBACK(on_form_submit_destroy), ctx);
                insert_widget_at_end(mv, btn); mini_append_text(mv, " "); trailing_newlines = 0;
            } else if (type == "checkbox") {
                GtkWidget* cb = gtk_check_button_new();
                if (has_bool_attr(tag_body, "checked")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cb), TRUE);
                insert_widget_at_end(mv, cb); cur_form->fields.push_back({name, val, "checkbox", cb}); trailing_newlines = 0;
            } else if (type != "radio" && type != "file" && type != "image") {
                GtkWidget* ent = gtk_entry_new(); gtk_entry_set_width_chars(GTK_ENTRY(ent), 26);
                if (!val.empty()) gtk_entry_set_text(GTK_ENTRY(ent), val.c_str());
                if (!ph.empty()) gtk_entry_set_placeholder_text(GTK_ENTRY(ent), ph.c_str());
                if (type == "password") gtk_entry_set_visibility(GTK_ENTRY(ent), FALSE);
                gtk_style_context_add_class(gtk_widget_get_style_context(ent), "omnibox");
                auto* ctx = new FormSubmitCtx{mv, cur_form};
                g_signal_connect(ent, "activate", G_CALLBACK(on_form_submit_clicked), ctx);
                g_signal_connect(ent, "destroy", G_CALLBACK(on_form_submit_destroy), ctx);
                insert_widget_at_end(mv, ent); mini_append_text(mv, " ");
                cur_form->fields.push_back({name, "", "text", ent}); trailing_newlines = 0;
            }
            continue;
        }
        if (tag == "select" && cur_form && table_depth == 0) {
            flush_text();
            if (!closing) {
                active_select = gtk_combo_box_text_new();
                cur_form->fields.push_back({get_tag_attr(tag_body, "name"), "", "select", active_select});
                insert_widget_at_end(mv, active_select); mini_append_text(mv, " "); trailing_newlines = 0;
            } else {
                if (active_select && gtk_combo_box_get_active(GTK_COMBO_BOX(active_select)) < 0)
                    gtk_combo_box_set_active(GTK_COMBO_BOX(active_select), 0);
                active_select = nullptr;
            }
            continue;
        }
        if (tag == "option") {
            if (!closing && active_select) { in_option = true; option_val = get_tag_attr(tag_body, "value"); option_label.clear(); }
            else if (closing && in_option) {
                in_option = false;
                if (active_select) { std::string lbl = trim(option_label); gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(active_select), (lbl.empty() ? option_val : lbl).c_str()); }
            }
            continue;
        }
        if (tag == "textarea" && cur_form && table_depth == 0) {
            if (!closing) { in_textarea = true; textarea_name = get_tag_attr(tag_body, "name"); textarea_buf.clear(); }
            else if (in_textarea) {
                in_textarea = false; GtkWidget* tv = gtk_text_view_new(); gtk_widget_set_size_request(tv, 320, 72);
                gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), textarea_buf.c_str(), -1);
                insert_widget_at_end(mv, tv); mini_append_text(mv, "\n");
                cur_form->fields.push_back({textarea_name, "", "textarea", tv});
            }
            continue;
        }
        if (tag == "button" && cur_form && table_depth == 0) {
            if (!closing && !self_closing) { in_button = true; button_label.clear(); }
            else if (closing && in_button) {
                in_button = false; std::string lbl = trim(button_label);
                GtkWidget* btn = gtk_button_new_with_label((lbl.empty() ? "Submit" : lbl).c_str());
                gtk_style_context_add_class(gtk_widget_get_style_context(btn), "accent-btn");
                auto* ctx = new FormSubmitCtx{mv, cur_form};
                g_signal_connect(btn, "clicked", G_CALLBACK(on_form_submit_clicked), ctx);
                g_signal_connect(btn, "destroy", G_CALLBACK(on_form_submit_destroy), ctx);
                insert_widget_at_end(mv, btn); mini_append_text(mv, " "); trailing_newlines = 0;
            }
            continue;
        }

        if (tag == "table") {
            flush_link();
            if (!closing && !self_closing) { if (table_depth == 0) { ensure_newlines(1); table_rows.clear(); } table_depth++; }
            else if (closing && table_depth > 0 && --table_depth == 0) { insert_table_widget(mv, table_rows); table_rows.clear(); trailing_newlines = 1; }
            continue;
        }
        if (table_depth == 1 && tag == "tr") { if (!closing) table_rows.emplace_back(); continue; }
        if (table_depth == 1 && (tag == "td" || tag == "th")) {
            if (!closing) { if (table_rows.empty()) table_rows.emplace_back(); in_cell = true; cell_is_header = (tag == "th"); cell_text.clear(); cell_href.clear(); }
            else if (in_cell) { flush_text(); in_cell = false; if (!table_rows.empty()) table_rows.back().push_back({cell_text, cell_href, cell_is_header}); }
            continue;
        }

        if (tag == "img" && !closing && table_depth == 0) {
            flush_text(); std::string src = resolve_url(base_url, get_tag_attr(tag_body, "src"));
            std::string alt = trim(get_tag_attr(tag_body, "alt"));
            ensure_newlines(1); append_inline_image(mv, src, alt, img_count); ensure_newlines(1);
            continue;
        }

        if (!closing && !self_closing) {
            std::string icss = props_to_inline_css(computed);
            if (!icss.empty()) active_style = icss;
        } else if (closing && (tag == "span" || tag == "p" || tag == "div" || tag == "b" || tag == "strong" || tag == "em" || tag == "i")) {
            flush_text(); active_style.clear();
        }

        if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "h5" || tag == "h6") {
            if (!active_href.empty()) { ensure_link_space(); continue; }
            flush_link();
            if (!closing) { ensure_newlines(2); heading_level = tag[1] - '0'; }
            else { flush_text(); heading_level = 0; active_style.clear(); ensure_newlines(1); }
        } else if (tag == "br") { flush_text(); if (!active_href.empty()) ensure_link_space(); else if (table_depth == 0) { mini_append_text(mv, "\n"); trailing_newlines++; } }
        else if (tag == "hr") { flush_link(); ensure_newlines(1); mini_append_text(mv, "────────────────────────────────────────\n", "muted"); trailing_newlines = 1; }
        else if (tag == "p" || tag == "div" || tag == "section" || tag == "article" || tag == "header" || tag == "footer" || tag == "main") {
            if (!active_href.empty()) { flush_text(); ensure_link_space(); continue; }
            ensure_newlines((tag == "p" || tag == "article" || tag == "section") ? 2 : 1);
        } else if (tag == "small" || tag == "span") { flush_text(); if (!active_href.empty()) ensure_link_space(); }
        else if (tag == "li") { flush_link(); if (!closing && table_depth == 0) { ensure_newlines(1); mini_append_text(mv, "  • "); trailing_newlines = 0; } }
        else if (tag == "pre") { flush_link(); ensure_newlines(1); in_pre = !closing; }
        else if (tag == "blockquote") { flush_link(); ensure_newlines(1); in_quote = !closing; }
        else if (tag == "b" || tag == "strong") { flush_text(); if (!active_href.empty()) ensure_link_space(); else bold_depth = std::max(0, bold_depth + (closing ? -1 : 1)); }
        else if (tag == "i" || tag == "em") { flush_text(); italic_depth = std::max(0, italic_depth + (closing ? -1 : 1)); }
        else if (tag == "code") { flush_text(); code_depth = std::max(0, code_depth + (closing ? -1 : 1)); }
        else if (tag == "a") {
            flush_text();
            if (!closing) {
                std::string href = resolve_url(base_url, get_tag_attr(tag_body, "href"));
                if (table_depth > 0 && in_cell) { if (!href.empty() && cell_href.empty()) cell_href = href; }
                else if (!href.empty()) { active_href = href; link_buf.clear(); }
            } else flush_link();
        }
    }

    flush_link(); flush_text();
    if (flex_depth > 0 && !flex_items.empty()) insert_flex_grid_widget(mv, flex_items);
    if (table_depth > 0 && !table_rows.empty()) insert_table_widget(mv, table_rows);
    out_title = trim(html_unescape(out_title));
    if (out_title.empty()) out_title = base_url;

    GtkTextIter start; gtk_text_buffer_get_start_iter(mv->buffer, &start);
    // Calculate Complexity Score (0 - 100%)
    int complexity_pct = 0;
    if (total_bytes > 0) {
        int script_ratio = static_cast<int>((script_bytes * 100) / total_bytes);
        bool low_text = (out_snippet.size() < 60 && total_bytes > 15000);
        complexity_pct = std::min(100, script_ratio + (complex_tags_count * 8) + (low_text ? 40 : 0));
    }
    if (complexity_pct >= 40 && !mv->incognito && starts_with(base_url, "http")) {
        std::string badge = "⚡ Complex page layout detected (" + std::to_string(complexity_pct) + "% complexity).\n";
        gtk_text_buffer_insert_with_tags_by_name(mv->buffer, &start, badge.c_str(), static_cast<gint>(badge.size()), "muted", nullptr);
        mini_append_link(mv, "[ Switch to WebKit for full layout & JS ]", "mybrowser://action/open-webkit");
        mini_append_text(mv, "\n\n");
    }
    std::string hdr = std::string(mv->incognito ? "[MiniEngine Incognito]  " : "[MiniEngine]  ") +
                      base_url + "   (zoom: " + std::to_string(mv->zoom_pct) + "%)\n\n";
    gtk_text_buffer_insert_with_tags_by_name(mv->buffer, &start, hdr.c_str(), static_cast<gint>(hdr.size()), "muted", nullptr);
}
