#include "config.hpp"
#include "mini_engine.hpp"
#include "utils.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <sstream>

struct MiniFormField { std::string name; std::string fixed_val; GtkWidget* widget = nullptr; bool is_combo = false; };
struct MiniFormData { MiniView* mv = nullptr; std::string action; std::string method = "GET"; std::vector<MiniFormField> fields; };

static SoupSession* mini_soup() {
    static SoupSession* s = nullptr;
    if (!s) {
        s = soup_session_new();
        soup_session_set_user_agent(s, "Mozilla/5.0 (X11; Linux x86_64) Sasy-Browser-Mini/1.5.1");
        soup_session_set_timeout(s, 15);
    }
    return s;
}

static void cancel_all_requests(MiniView* mv) {
    if (mv->cancellable) { g_cancellable_cancel(mv->cancellable); g_object_unref(mv->cancellable); mv->cancellable = nullptr; }
    for (GCancellable* c : mv->img_cancellables) { if (c) { g_cancellable_cancel(c); g_object_unref(c); } }
    mv->img_cancellables.clear();
}

static void clear_forms(MiniView* mv) {
    for (MiniFormData* f : mv->forms) delete f;
    mv->forms.clear();
}

static std::string resolve_url(const std::string& base, const std::string& raw) {
    std::string r = trim(html_unescape(raw));
    if (r.empty() || r[0] == '#' || starts_with(to_lower(r), "javascript:") || starts_with(to_lower(r), "data:")) return "";
    if (starts_with(r, "http://") || starts_with(r, "https://")) return r;
    size_t sc = base.find("://");
    if (sc == std::string::npos) return r;
    std::string scheme = base.substr(0, sc);
    if (starts_with(r, "//")) return scheme + ":" + r;
    size_t path_pos = base.find('/', sc + 3);
    std::string origin = (path_pos == std::string::npos) ? base : base.substr(0, path_pos);
    if (r[0] == '/') return origin + r;
    std::string base_no_q = base;
    size_t q = base_no_q.find_first_of("?#");
    if (q != std::string::npos) base_no_q = base_no_q.substr(0, q);
    if (r[0] == '?') return base_no_q + r;
    size_t sl = base_no_q.rfind('/');
    std::string dir = (sl == std::string::npos || sl < sc + 3) ? (origin + "/") : base_no_q.substr(0, sl + 1);
    return dir + r;
}

static std::string get_attr(const std::string& tag, const std::string& name) {
    std::string low = to_lower(tag), key = to_lower(name);
    size_t pos = 0;
    while ((pos = low.find(key, pos)) != std::string::npos) {
        if (pos > 0 && !std::isspace(static_cast<unsigned char>(low[pos - 1]))) { pos += key.size(); continue; }
        size_t p = pos + key.size();
        while (p < tag.size() && std::isspace(static_cast<unsigned char>(tag[p]))) p++;
        if (p >= tag.size() || tag[p] != '=') { pos = p; continue; }
        p++;
        while (p < tag.size() && std::isspace(static_cast<unsigned char>(tag[p]))) p++;
        if (p >= tag.size()) return "";
        char q = tag[p];
        if (q == '"' || q == '\'') {
            size_t e = tag.find(q, p + 1);
            return e == std::string::npos ? "" : html_unescape(tag.substr(p + 1, e - p - 1));
        }
        size_t e = tag.find_first_of(" \t\r\n>", p);
        return html_unescape(tag.substr(p, e == std::string::npos ? std::string::npos : e - p));
    }
    return "";
}

static void apply_mini_css(MiniView* mv) {
    if (!mv || !mv->css) return;
    double px = 15.0 * (mv->zoom_pct / 100.0);
    std::string bg = mv->light_theme ? "#ffffff" : "#0e0f12";
    std::string fg = mv->light_theme ? "#202124" : "#e8eaed";
    std::string bar_bg = mv->light_theme ? "#eef1f5" : "#16161a";
    std::string bdr = mv->light_theme ? "#d8dde4" : "#2e2e36";
    std::string acc = mv->light_theme ? "#1a73e8" : "#8ab4f8";
    std::string css_str =
        "textview, textview text { background-color: " + bg + "; color: " + fg + "; font-size: " + std::to_string(static_cast<int>(px)) + "px; }\n"
        ".mini-bar { background-color: " + bar_bg + "; color: " + fg + "; border-bottom: 1px solid " + bdr + "; padding: 4px 10px; }\n"
        ".mini-bar label { color: " + fg + "; font-size: 12px; }\n"
        ".mini-spa { background-color: " + bar_bg + "; border-bottom: 1px solid " + acc + "; padding: 6px 10px; }\n"
        ".mini-spa label { color: " + fg + "; font-size: 12px; }\n";
    gtk_css_provider_load_from_data(mv->css, css_str.c_str(), -1, nullptr);

    if (mv->buffer) {
        GtkTextTagTable* tt = gtk_text_buffer_get_tag_table(mv->buffer);
        if (GtkTextTag* lt = gtk_text_tag_table_lookup(tt, "link")) g_object_set(lt, "foreground", acc.c_str(), nullptr);
        if (GtkTextTag* qt = gtk_text_tag_table_lookup(tt, "quote")) g_object_set(qt, "foreground", mv->light_theme ? "#5f6368" : "#9aa0a6", nullptr);
        if (GtkTextTag* ct = gtk_text_tag_table_lookup(tt, "code")) g_object_set(ct, "paragraph-background", mv->light_theme ? "#f1f3f4" : "#1b1c22", nullptr);
    }
}

struct ImgCtx { std::shared_ptr<bool> alive; GtkWidget* img; GCancellable* cancel; SoupMessage* msg; };
static void on_img_loaded(GObject* src, GAsyncResult* res, gpointer data) {
    auto* ctx = static_cast<ImgCtx*>(data);
    GError* err = nullptr;
    GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
    if (!err && bytes && *ctx->alive && !g_cancellable_is_cancelled(ctx->cancel) && GTK_IS_IMAGE(ctx->img)) {
        gsize sz = 0;
        const guchar* raw = static_cast<const guchar*>(g_bytes_get_data(bytes, &sz));
        if (raw && sz > 0 && sz <= 2 * 1024 * 1024) {
            GdkPixbufLoader* ldr = gdk_pixbuf_loader_new();
            if (gdk_pixbuf_loader_write(ldr, raw, sz, nullptr) && gdk_pixbuf_loader_close(ldr, nullptr)) {
                if (GdkPixbuf* pb = gdk_pixbuf_loader_get_pixbuf(ldr)) {
                    int w = gdk_pixbuf_get_width(pb), h = gdk_pixbuf_get_height(pb);
                    if (w > 640 || h > 480) {
                        double sc = std::min(640.0 / w, 480.0 / h);
                        if (GdkPixbuf* sp = gdk_pixbuf_scale_simple(pb, std::max(1, static_cast<int>(w * sc)), std::max(1, static_cast<int>(h * sc)), GDK_INTERP_BILINEAR)) {
                            gtk_image_set_from_pixbuf(GTK_IMAGE(ctx->img), sp); g_object_unref(sp);
                        }
                    } else gtk_image_set_from_pixbuf(GTK_IMAGE(ctx->img), pb);
                    gtk_widget_show(ctx->img);
                }
            }
            g_object_unref(ldr);
        }
    }
    if (err) g_error_free(err);
    if (bytes) g_bytes_unref(bytes);
    if (ctx->msg) g_object_unref(ctx->msg);
    if (ctx->cancel) g_object_unref(ctx->cancel);
    delete ctx;
}

static void fetch_inline_image(MiniView* mv, GtkWidget* img, const std::string& url) {
    if (!mv || mv->block_images || url.empty() || mv->img_cancellables.size() >= 25) return;
    SoupMessage* msg = soup_message_new("GET", url.c_str());
    if (!msg) return;
    GCancellable* c = g_cancellable_new();
    mv->img_cancellables.push_back(G_CANCELLABLE(g_object_ref(c)));
    soup_session_send_and_read_async(mini_soup(), msg, G_PRIORITY_LOW, c, on_img_loaded, new ImgCtx{mv->alive, img, c, msg});
}

static void submit_mini_form(MiniFormData* form) {
    if (!form || !form->mv) return;
    std::string q;
    for (const auto& f : form->fields) {
        if (f.name.empty()) continue;
        std::string val = f.fixed_val;
        if (f.widget) {
            if (f.is_combo) {
                gchar* t = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(f.widget));
                if (t) { val = t; g_free(t); }
            } else {
                const gchar* t = gtk_entry_get_text(GTK_ENTRY(f.widget));
                val = t ? t : "";
            }
        }
        if (!q.empty()) q += "&";
        q += url_encode(f.name) + "=" + url_encode(val);
    }
    std::string act = form->action.empty() ? form->mv->current_url : form->action;
    if (to_lower(form->method) == "post") {
        MiniView* mv = form->mv;
        cancel_all_requests(mv);
        mv->loading = true;
        if (mv->on_loading) mv->on_loading(true);
        SoupMessage* msg = soup_message_new("POST", act.c_str());
        if (!msg) return;
        GBytes* body = g_bytes_new(q.data(), q.size());
        soup_message_set_request_body_from_bytes(msg, "application/x-www-form-urlencoded", body);
        g_bytes_unref(body);
        mv->cancellable = g_cancellable_new();
        struct PostCtx { std::shared_ptr<bool> alive; MiniView* mv; SoupMessage* msg; std::string url; GCancellable* c; };
        auto* pctx = new PostCtx{mv->alive, mv, msg, act, G_CANCELLABLE(g_object_ref(mv->cancellable))};
        soup_session_send_and_read_async(mini_soup(), msg, G_PRIORITY_DEFAULT, pctx->c,
            +[](GObject* src, GAsyncResult* res, gpointer d) {
                auto* ctx = static_cast<PostCtx*>(d);
                GError* err = nullptr;
                GBytes* b = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
                if (!err && b && *ctx->alive && !g_cancellable_is_cancelled(ctx->c)) {
                    gsize sz = 0; const char* dt = static_cast<const char*>(g_bytes_get_data(b, &sz));
                    const char* eff = soup_message_get_uri(ctx->msg) ? g_uri_to_string(soup_message_get_uri(ctx->msg)) : nullptr;
                    std::string final_u = eff ? eff : ctx->url;
                    if (eff) g_free(const_cast<char*>(eff));
                    extern void mini_render_html(MiniView*, const std::string&, const std::string&, bool);
                    if (dt) mini_render_html(ctx->mv, final_u, std::string(dt, sz), true);
                }
                if (err) g_error_free(err);
                if (b) g_bytes_unref(b);
                if (ctx->msg) g_object_unref(ctx->msg);
                if (ctx->c) g_object_unref(ctx->c);
                delete ctx;
            }, pctx);
    } else {
        size_t hash = act.find('#'); if (hash != std::string::npos) act = act.substr(0, hash);
        std::string target = act + (act.find('?') == std::string::npos ? "?" : "&") + q;
        mini_view_load_uri(form->mv, target, true);
    }
}

void mini_render_html(MiniView* mv, const std::string& url, const std::string& html, bool push_history) {
    if (!mv || !mv->buffer) return;
    clear_forms(mv);
    gtk_text_buffer_set_text(mv->buffer, "", 0);
    gtk_widget_hide(mv->spa_bar);
    mv->current_url = url;
    mv->current_title = extract_domain(url);
    if (mv->current_title.empty()) mv->current_title = url;
    if (push_history && (mv->history.empty() || mv->history[mv->hist_idx] != url)) {
        if (mv->hist_idx + 1 < static_cast<int>(mv->history.size())) mv->history.resize(mv->hist_idx + 1);
        mv->history.push_back(url);
        mv->hist_idx = static_cast<int>(mv->history.size()) - 1;
    }

    GtkTextIter it;
    gtk_text_buffer_get_end_iter(mv->buffer, &it);
    auto insert_nl = [&](int count = 1) {
        GtkTextIter end; gtk_text_buffer_get_end_iter(mv->buffer, &end);
        std::string txt(count, '\n');
        gtk_text_buffer_insert(mv->buffer, &end, txt.c_str(), static_cast<gint>(txt.size()));
    };
    auto insert_tagged = [&](const std::string& txt, const char* tag_name, const std::string& href = "") {
        if (txt.empty()) return;
        GtkTextIter start, end;
        gtk_text_buffer_get_end_iter(mv->buffer, &start);
        gint off = gtk_text_iter_get_offset(&start);
        gtk_text_buffer_insert(mv->buffer, &start, txt.c_str(), static_cast<gint>(txt.size()));
        gtk_text_buffer_get_iter_at_offset(mv->buffer, &start, off);
        gtk_text_buffer_get_end_iter(mv->buffer, &end);
        if (!href.empty()) {
            GtkTextTag* lt = gtk_text_buffer_create_tag(mv->buffer, nullptr, "foreground", mv->light_theme ? "#1a73e8" : "#8ab4f8", "underline", PANGO_UNDERLINE_SINGLE, nullptr);
            g_object_set_data_full(G_OBJECT(lt), "href", g_strdup(href.c_str()), g_free);
            gtk_text_buffer_apply_tag(mv->buffer, lt, &start, &end);
        } else if (tag_name) {
            gtk_text_buffer_apply_tag_by_name(mv->buffer, tag_name, &start, &end);
        }
    };

    std::string base_url = url;
    std::vector<std::string> tag_stack;
    std::string cur_href;
    bool in_title = false, in_skip = false, in_pre = false, in_noscript = false, spa_hint = false, has_script = false;
    std::string title_buf, noscript_buf;
    size_t visible_chars = 0;
    MiniFormData* cur_form = nullptr;
    GtkWidget* cur_select = nullptr;
    std::string cur_select_name;
    bool in_option = false; std::string opt_val, opt_txt;
    bool in_table = false; GtkWidget* grid = nullptr; int tbl_r = 0, tbl_c = 0; bool in_cell = false; std::string cell_txt;

    size_t i = 0;
    while (i < html.size()) {
        if (html[i] == '<') {
            size_t gt = html.find('>', i + 1);
            if (gt == std::string::npos) break;
            std::string raw_tag = html.substr(i + 1, gt - i - 1);
            i = gt + 1;
            if (raw_tag.empty() || raw_tag[0] == '!') continue;
            bool closing = (raw_tag[0] == '/');
            size_t ns = closing ? 1 : 0;
            while (ns < raw_tag.size() && std::isspace(static_cast<unsigned char>(raw_tag[ns]))) ns++;
            size_t ne = ns;
            while (ne < raw_tag.size() && !std::isspace(static_cast<unsigned char>(raw_tag[ne])) && raw_tag[ne] != '/') ne++;
            std::string tname = to_lower(raw_tag.substr(ns, ne - ns));

            if (tname == "script") { has_script = true; in_skip = !closing; continue; }
            if (tname == "style" || tname == "svg" || tname == "template") { in_skip = !closing; continue; }
            if (tname == "noscript") {
                in_noscript = !closing; in_skip = !closing;
                if (closing && to_lower(noscript_buf).find("javascript") != std::string::npos) spa_hint = true;
                noscript_buf.clear(); continue;
            }
            if (in_skip) continue;
            if (tname == "title") {
                in_title = !closing;
                if (closing && !trim(title_buf).empty()) mv->current_title = trim(title_buf);
                title_buf.clear(); continue;
            }
            if (tname == "base" && !closing) { std::string h = resolve_url(base_url, get_attr(raw_tag, "href")); if (!h.empty()) base_url = h; continue; }
            if (tname == "br") { if (in_cell) cell_txt += "\n"; else insert_nl(1); continue; }
            if (tname == "hr") { insert_nl(1); insert_tagged("────────────────────────────────────────", "quote"); insert_nl(1); continue; }

            if (tname == "table") {
                if (!closing && !in_table) { in_table = true; tbl_r = 0; tbl_c = 0; grid = gtk_grid_new(); gtk_grid_set_column_spacing(GTK_GRID(grid), 12); gtk_grid_set_row_spacing(GTK_GRID(grid), 6); }
                else if (closing && in_table) {
                    in_table = false;
                    if (grid && tbl_r > 0) {
                        insert_nl(1);
                        GtkTextIter end; gtk_text_buffer_get_end_iter(mv->buffer, &end);
                        GtkTextChildAnchor* anc = gtk_text_buffer_create_child_anchor(mv->buffer, &end);
                        gtk_text_view_add_child_at_anchor(GTK_TEXT_VIEW(mv->text_view), grid, anc);
                        gtk_widget_show_all(grid); insert_nl(1);
                    }
                    grid = nullptr;
                }
                continue;
            }
            if (in_table && tname == "tr") { if (!closing) tbl_c = 0; else if (tbl_r < 80) tbl_r++; continue; }
            if (in_table && (tname == "td" || tname == "th")) {
                if (!closing) { in_cell = true; cell_txt.clear(); }
                else {
                    in_cell = false;
                    if (grid && tbl_r < 80 && tbl_c < 10) {
                        GtkWidget* lbl = gtk_label_new(trim(cell_txt).c_str());
                        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f); gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE); gtk_label_set_max_width_chars(GTK_LABEL(lbl), 28);
                        gtk_grid_attach(GTK_GRID(grid), lbl, tbl_c++, tbl_r, 1, 1);
                    }
                }
                continue;
            }

            if (tname == "form") {
                if (!closing) {
                    cur_form = new MiniFormData(); cur_form->mv = mv;
                    std::string act = get_attr(raw_tag, "action");
                    cur_form->action = act.empty() ? base_url : resolve_url(base_url, act);
                    std::string mt = get_attr(raw_tag, "method");
                    cur_form->method = mt.empty() ? "GET" : mt;
                    mv->forms.push_back(cur_form);
                } else cur_form = nullptr;
                continue;
            }
            if (cur_form && tname == "input" && !closing) {
                std::string tp = to_lower(get_attr(raw_tag, "type")); if (tp.empty()) tp = "text";
                std::string nm = get_attr(raw_tag, "name"), vl = get_attr(raw_tag, "value");
                if (tp == "hidden") { cur_form->fields.push_back({nm, vl, nullptr, false}); }
                else if (tp == "submit" || tp == "button") {
                    GtkWidget* btn = gtk_button_new_with_label(vl.empty() ? "Submit" : vl.c_str());
                    g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ submit_mini_form(static_cast<MiniFormData*>(d)); }), cur_form);
                    GtkTextIter end; gtk_text_buffer_get_end_iter(mv->buffer, &end);
                    gtk_text_view_add_child_at_anchor(GTK_TEXT_VIEW(mv->text_view), btn, gtk_text_buffer_create_child_anchor(mv->buffer, &end));
                    gtk_widget_show(btn);
                } else if (tp == "text" || tp == "search" || tp == "email" || tp == "password" || tp == "url") {
                    GtkWidget* en = gtk_entry_new();
                    if (!vl.empty()) gtk_entry_set_text(GTK_ENTRY(en), vl.c_str());
                    std::string ph = get_attr(raw_tag, "placeholder");
                    if (!ph.empty()) gtk_entry_set_placeholder_text(GTK_ENTRY(en), ph.c_str());
                    if (tp == "password") gtk_entry_set_visibility(GTK_ENTRY(en), FALSE);
                    gtk_widget_set_size_request(en, 220, -1);
                    g_signal_connect(en, "activate", G_CALLBACK(+[](GtkEntry*, gpointer d){ submit_mini_form(static_cast<MiniFormData*>(d)); }), cur_form);
                    cur_form->fields.push_back({nm, "", en, false});
                    GtkTextIter end; gtk_text_buffer_get_end_iter(mv->buffer, &end);
                    gtk_text_view_add_child_at_anchor(GTK_TEXT_VIEW(mv->text_view), en, gtk_text_buffer_create_child_anchor(mv->buffer, &end));
                    gtk_widget_show(en);
                }
                continue;
            }
            if (cur_form && tname == "select") {
                if (!closing) { cur_select = gtk_combo_box_text_new(); cur_select_name = get_attr(raw_tag, "name"); }
                else if (cur_select) {
                    gtk_combo_box_set_active(GTK_COMBO_BOX(cur_select), 0);
                    cur_form->fields.push_back({cur_select_name, "", cur_select, true});
                    GtkTextIter end; gtk_text_buffer_get_end_iter(mv->buffer, &end);
                    gtk_text_view_add_child_at_anchor(GTK_TEXT_VIEW(mv->text_view), cur_select, gtk_text_buffer_create_child_anchor(mv->buffer, &end));
                    gtk_widget_show(cur_select); cur_select = nullptr;
                }
                continue;
            }
            if (cur_select && tname == "option") {
                if (!closing) { in_option = true; opt_val = get_attr(raw_tag, "value"); opt_txt.clear(); }
                else { in_option = false; std::string lbl = trim(opt_txt); if (lbl.empty()) lbl = opt_val; if (!lbl.empty()) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cur_select), lbl.c_str()); }
                continue;
            }
            if (cur_form && tname == "button" && !closing) {
                GtkWidget* btn = gtk_button_new_with_label("Go");
                g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ submit_mini_form(static_cast<MiniFormData*>(d)); }), cur_form);
                GtkTextIter end; gtk_text_buffer_get_end_iter(mv->buffer, &end);
                gtk_text_view_add_child_at_anchor(GTK_TEXT_VIEW(mv->text_view), btn, gtk_text_buffer_create_child_anchor(mv->buffer, &end));
                gtk_widget_show(btn); continue;
            }

            if (tname == "img" && !closing) {
                std::string src_u = resolve_url(base_url, get_attr(raw_tag, "src"));
                if (!src_u.empty() && !mv->block_images) {
                    GtkWidget* im = gtk_image_new();
                    gtk_widget_set_no_show_all(im, TRUE);
                    GtkTextIter end; gtk_text_buffer_get_end_iter(mv->buffer, &end);
                    gtk_text_view_add_child_at_anchor(GTK_TEXT_VIEW(mv->text_view), im, gtk_text_buffer_create_child_anchor(mv->buffer, &end));
                    fetch_inline_image(mv, im, src_u);
                } else {
                    std::string alt = trim(get_attr(raw_tag, "alt"));
                    if (!alt.empty()) insert_tagged("[" + alt + "]", "quote");
                }
                continue;
            }

            if (tname == "a") { cur_href = closing ? "" : resolve_url(base_url, get_attr(raw_tag, "href")); continue; }
            if (tname == "pre") { in_pre = !closing; if (closing) insert_nl(1); continue; }
            if (tname == "p" || tname == "div" || tname == "section" || tname == "article" || tname == "blockquote" || tname == "h1" || tname == "h2" || tname == "h3" || tname == "h4" || tname == "h5" || tname == "h6" || tname == "li") {
                if (!closing) {
                    if (tname == "li") insert_tagged("  • ", nullptr);
                    else if (tname == "h1" || tname == "h2" || tname == "h3" || tname == "h4" || tname == "h5" || tname == "h6") insert_nl(1);
                    tag_stack.push_back(tname);
                } else {
                    if (!tag_stack.empty()) tag_stack.pop_back();
                    insert_nl((tname == "li" || tname == "div") ? 1 : 2);
                }
                continue;
            }
            if (tname == "b" || tname == "strong" || tname == "em" || tname == "i" || tname == "code") {
                if (!closing) tag_stack.push_back(tname);
                else if (!tag_stack.empty()) tag_stack.pop_back();
            }
            continue;
        }

        size_t lt = html.find('<', i);
        std::string chunk = (lt == std::string::npos) ? html.substr(i) : html.substr(i, lt - i);
        i = (lt == std::string::npos) ? html.size() : lt;
        if (in_noscript) { noscript_buf += chunk; continue; }
        if (in_skip) continue;
        if (in_title) { title_buf += html_unescape(chunk); continue; }
        if (in_option) { opt_txt += html_unescape(chunk); continue; }
        if (in_cell) { cell_txt += html_unescape(chunk); continue; }

        std::string clean;
        if (in_pre) { clean = html_unescape(chunk); }
        else {
            std::string dec = html_unescape(chunk);
            bool sp = false;
            for (char c : dec) {
                if (std::isspace(static_cast<unsigned char>(c))) { if (!sp) { clean.push_back(' '); sp = true; } }
                else { clean.push_back(c); sp = false; }
            }
        }
        if (clean.empty() || clean == " ") {
            if (clean == " " && gtk_text_buffer_get_char_count(mv->buffer) > 0) insert_tagged(" ", nullptr);
            continue;
        }
        visible_chars += trim(clean).size();

        const char* active_tag = nullptr;
        for (auto it_t = tag_stack.rbegin(); it_t != tag_stack.rend(); ++it_t) {
            if (*it_t == "h1") { active_tag = "h1"; break; }
            if (*it_t == "h2") { active_tag = "h2"; break; }
            if (*it_t == "h3" || *it_t == "h4" || *it_t == "h5" || *it_t == "h6") { active_tag = "h3"; break; }
            if (*it_t == "code" || *it_t == "pre") { active_tag = "code"; break; }
            if (*it_t == "blockquote") { active_tag = "quote"; break; }
            if (*it_t == "b" || *it_t == "strong") { active_tag = "bold"; break; }
            if (*it_t == "em" || *it_t == "i") { active_tag = "italic"; break; }
        }
        insert_tagged(clean, active_tag, cur_href);
    }

    if ((spa_hint || (has_script && visible_chars < 140)) && mv->spa_bar) gtk_widget_show_all(mv->spa_bar);
    if (mv->top_label) gtk_label_set_text(GTK_LABEL(mv->top_label), ("[MiniEngine] " + url).c_str());
    mv->loading = false;
    if (mv->on_loading) mv->on_loading(false);
    if (mv->on_navigated) mv->on_navigated(mv->current_url, mv->current_title);
}

static std::string tag_href_at(GtkWidget* tv, double x, double y) {
    gint bx = 0, by = 0;
    gtk_text_view_window_to_buffer_coords(GTK_TEXT_VIEW(tv), GTK_TEXT_WINDOW_WIDGET, static_cast<gint>(x), static_cast<gint>(y), &bx, &by);
    GtkTextIter it; gtk_text_view_get_iter_at_location(GTK_TEXT_VIEW(tv), &it, bx, by);
    GSList* tags = gtk_text_iter_get_tags(&it);
    std::string out;
    for (GSList* l = tags; l; l = l->next) {
        if (const char* h = static_cast<const char*>(g_object_get_data(G_OBJECT(l->data), "href"))) { out = h; break; }
    }
    g_slist_free(tags);
    return out;
}

static gboolean on_mini_motion(GtkWidget* tv, GdkEventMotion* ev, gpointer) {
    std::string href = tag_href_at(tv, ev->x, ev->y);
    GdkWindow* win = gtk_text_view_get_window(GTK_TEXT_VIEW(tv), GTK_TEXT_WINDOW_TEXT);
    if (win) {
        GdkCursor* cur = gdk_cursor_new_from_name(gtk_widget_get_display(tv), href.empty() ? "text" : "pointer");
        gdk_window_set_cursor(win, cur);
        if (cur) g_object_unref(cur);
    }
    return FALSE;
}

static gboolean on_mini_btn_release(GtkWidget* tv, GdkEventButton* ev, gpointer d) {
    auto* mv = static_cast<MiniView*>(d);
    if (!mv || gtk_text_buffer_get_has_selection(mv->buffer)) return FALSE;
    std::string href = tag_href_at(tv, ev->x, ev->y);
    if (ev->button == 1 && !href.empty()) { mini_view_load_uri(mv, href, true); return TRUE; }
    if (ev->button == 2 && !href.empty()) { if (mv->on_open_new_tab) mv->on_open_new_tab(href); return TRUE; }
    if (ev->button == 3) {
        GtkWidget* menu = gtk_menu_new();
        auto add = [&](const char* lbl, std::function<void()> fn) {
            GtkWidget* it = gtk_menu_item_new_with_label(lbl);
            auto* fp = new std::function<void()>(std::move(fn));
            g_signal_connect(it, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer p){ (*static_cast<std::function<void()>*>(p))(); }), fp);
            g_signal_connect(it, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer p){ delete static_cast<std::function<void()>*>(p); }), fp);
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), it);
        };
        if (!href.empty()) {
            add("Open Link", [mv, href](){ mini_view_load_uri(mv, href, true); });
            add("Open in New Tab", [mv, href](){ if (mv->on_open_new_tab) mv->on_open_new_tab(href); });
            add("Download Link", [mv, href](){ if (mv->on_download) mv->on_download(href); });
        }
        add("Open Page in WebKit Engine", [mv](){ if (mv->on_open_webkit) mv->on_open_webkit(mv->current_url); });
        gtk_widget_show_all(menu);
        gtk_menu_popup_at_pointer(GTK_MENU(menu), reinterpret_cast<GdkEvent*>(ev));
        return TRUE;
    }
    return FALSE;
}

MiniView* mini_view_create(bool light_theme, bool block_images, int zoom_pct) {
    auto* mv = new MiniView();
    mv->light_theme = light_theme; mv->block_images = block_images; mv->zoom_pct = zoom_pct;
    mv->outer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    mv->css = gtk_css_provider_new();

    mv->top_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(mv->top_bar), "mini-bar");
    gtk_style_context_add_provider(gtk_widget_get_style_context(mv->top_bar), GTK_STYLE_PROVIDER(mv->css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    mv->top_label = gtk_label_new("[MiniEngine]");
    gtk_label_set_xalign(GTK_LABEL(mv->top_label), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(mv->top_label), PANGO_ELLIPSIZE_END);
    GtkWidget* wk_btn = gtk_button_new_with_label("Open in WebKit");
    gtk_style_context_add_class(gtk_widget_get_style_context(wk_btn), "drawer-btn");
    g_signal_connect(wk_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ auto* m = static_cast<MiniView*>(d); if (m->on_open_webkit) m->on_open_webkit(m->current_url); }), mv);
    gtk_box_pack_start(GTK_BOX(mv->top_bar), mv->top_label, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(mv->top_bar), wk_btn, FALSE, FALSE, 0);

    mv->spa_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(mv->spa_bar), "mini-spa");
    gtk_style_context_add_provider(gtk_widget_get_style_context(mv->spa_bar), GTK_STYLE_PROVIDER(mv->css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_widget_set_no_show_all(mv->spa_bar, TRUE);
    GtkWidget* spa_lbl = gtk_label_new("This page looks interactive (requires JavaScript).");
    GtkWidget* spa_btn = gtk_button_new_with_label("Switch to WebKit");
    gtk_style_context_add_class(gtk_widget_get_style_context(spa_btn), "accent-btn");
    g_signal_connect(spa_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d){ auto* m = static_cast<MiniView*>(d); if (m->on_open_webkit) m->on_open_webkit(m->current_url); }), mv);
    gtk_box_pack_start(GTK_BOX(mv->spa_bar), spa_lbl, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(mv->spa_bar), spa_btn, FALSE, FALSE, 0);

    mv->scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(mv->scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    mv->text_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(mv->text_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(mv->text_view), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(mv->text_view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(mv->text_view), 26);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(mv->text_view), 26);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(mv->text_view), 18);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(mv->text_view), 24);
    gtk_style_context_add_provider(gtk_widget_get_style_context(mv->text_view), GTK_STYLE_PROVIDER(mv->css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_widget_add_events(mv->text_view, GDK_POINTER_MOTION_MASK | GDK_BUTTON_RELEASE_MASK);
    g_signal_connect(mv->text_view, "motion-notify-event", G_CALLBACK(on_mini_motion), mv);
    g_signal_connect(mv->text_view, "button-release-event", G_CALLBACK(on_mini_btn_release), mv);

    mv->buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(mv->text_view));
    gtk_text_buffer_create_tag(mv->buffer, "h1", "scale", 1.75, "weight", PANGO_WEIGHT_BOLD, nullptr);
    gtk_text_buffer_create_tag(mv->buffer, "h2", "scale", 1.40, "weight", PANGO_WEIGHT_BOLD, nullptr);
    gtk_text_buffer_create_tag(mv->buffer, "h3", "scale", 1.18, "weight", PANGO_WEIGHT_BOLD, nullptr);
    gtk_text_buffer_create_tag(mv->buffer, "bold", "weight", PANGO_WEIGHT_BOLD, nullptr);
    gtk_text_buffer_create_tag(mv->buffer, "italic", "style", PANGO_STYLE_ITALIC, nullptr);
    gtk_text_buffer_create_tag(mv->buffer, "code", "family", "monospace", "scale", 0.92, nullptr);
    gtk_text_buffer_create_tag(mv->buffer, "quote", "left-margin", 18, "style", PANGO_STYLE_ITALIC, nullptr);

    gtk_container_add(GTK_CONTAINER(mv->scroll), mv->text_view);
    gtk_box_pack_start(GTK_BOX(mv->outer_box), mv->top_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mv->outer_box), mv->spa_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mv->outer_box), mv->scroll, TRUE, TRUE, 0);
    apply_mini_css(mv);
    return mv;
}

void mini_view_destroy(MiniView* mv) {
    if (!mv) return;
    *mv->alive = false;
    cancel_all_requests(mv);
    clear_forms(mv);
    if (mv->outer_box) { gtk_widget_destroy(mv->outer_box); mv->outer_box = nullptr; }
    if (mv->css) { g_object_unref(mv->css); mv->css = nullptr; }
    delete mv;
}

void mini_view_set_theme(MiniView* mv, bool light) { if (mv) { mv->light_theme = light; apply_mini_css(mv); } }
void mini_view_set_zoom(MiniView* mv, int zoom_pct) { if (mv) { mv->zoom_pct = zoom_pct; apply_mini_css(mv); } }
void mini_view_stop(MiniView* mv) { if (mv) { cancel_all_requests(mv); mv->loading = false; if (mv->on_loading) mv->on_loading(false); } }
bool mini_view_can_go_back(const MiniView* mv) { return mv && mv->hist_idx > 0; }
bool mini_view_can_go_forward(const MiniView* mv) { return mv && mv->hist_idx + 1 < static_cast<int>(mv->history.size()); }
void mini_view_go_back(MiniView* mv) { if (mini_view_can_go_back(mv)) mini_view_load_uri(mv, mv->history[--mv->hist_idx], false); }
void mini_view_go_forward(MiniView* mv) { if (mini_view_can_go_forward(mv)) mini_view_load_uri(mv, mv->history[++mv->hist_idx], false); }
void mini_view_reload(MiniView* mv) { if (mv && !mv->current_url.empty()) mini_view_load_uri(mv, mv->current_url, false); }

void mini_view_find(MiniView* mv, const std::string& text, bool forward) {
    if (!mv || !mv->buffer || text.empty()) return;
    GtkTextIter cur, ms, me;
    GtkTextMark* ins = gtk_text_buffer_get_insert(mv->buffer);
    gtk_text_buffer_get_iter_at_mark(mv->buffer, &cur, ins);
    if (gtk_text_buffer_get_selection_bounds(mv->buffer, &ms, &me)) cur = forward ? me : ms;
    gboolean ok = forward
        ? gtk_text_iter_forward_search(&cur, text.c_str(), GTK_TEXT_SEARCH_CASE_INSENSITIVE, &ms, &me, nullptr)
        : gtk_text_iter_backward_search(&cur, text.c_str(), GTK_TEXT_SEARCH_CASE_INSENSITIVE, &ms, &me, nullptr);
    if (!ok) {
        if (forward) gtk_text_buffer_get_start_iter(mv->buffer, &cur); else gtk_text_buffer_get_end_iter(mv->buffer, &cur);
        ok = forward
            ? gtk_text_iter_forward_search(&cur, text.c_str(), GTK_TEXT_SEARCH_CASE_INSENSITIVE, &ms, &me, nullptr)
            : gtk_text_iter_backward_search(&cur, text.c_str(), GTK_TEXT_SEARCH_CASE_INSENSITIVE, &ms, &me, nullptr);
    }
    if (ok) {
        gtk_text_buffer_select_range(mv->buffer, &ms, &me);
        gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(mv->text_view), &ms, 0.15, FALSE, 0.0, 0.0);
    }
}
void mini_view_clear_find(MiniView* mv) {
    if (!mv || !mv->buffer) return;
    GtkTextIter it; gtk_text_buffer_get_start_iter(mv->buffer, &it);
    gtk_text_buffer_select_range(mv->buffer, &it, &it);
}

void mini_view_load_uri(MiniView* mv, const std::string& url, bool push_history) {
    if (!mv || url.empty()) return;
    cancel_all_requests(mv);
    mv->current_url = url; mv->loading = true;
    if (mv->top_label) gtk_label_set_text(GTK_LABEL(mv->top_label), ("[MiniEngine] Loading " + url + "...").c_str());
    if (mv->on_loading) mv->on_loading(true);
    SoupMessage* msg = soup_message_new("GET", url.c_str());
    if (!msg) { mini_render_html(mv, url, "<h1>Invalid URL</h1>", push_history); return; }
    mv->cancellable = g_cancellable_new();
    struct PageCtx { std::shared_ptr<bool> alive; MiniView* mv; SoupMessage* msg; std::string url; bool push; GCancellable* c; };
    auto* ctx = new PageCtx{mv->alive, mv, msg, url, push_history, G_CANCELLABLE(g_object_ref(mv->cancellable))};
    soup_session_send_and_read_async(mini_soup(), msg, G_PRIORITY_DEFAULT, ctx->c,
        +[](GObject* src, GAsyncResult* res, gpointer d) {
            auto* c = static_cast<PageCtx*>(d);
            GError* err = nullptr;
            GBytes* b = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
            if (*c->alive && !g_cancellable_is_cancelled(c->c)) {
                if (err) {
                    mini_render_html(c->mv, c->url, "<h1>Connection Error</h1><p>" + html_escape(err->message ? err->message : "Failed") + "</p>", c->push);
                } else if (b) {
                    gsize sz = 0; const char* dt = static_cast<const char*>(g_bytes_get_data(b, &sz));
                    const char* eff = soup_message_get_uri(c->msg) ? g_uri_to_string(soup_message_get_uri(c->msg)) : nullptr;
                    std::string fu = eff ? eff : c->url; if (eff) g_free(const_cast<char*>(eff));
                    SoupMessageHeaders* hdr = soup_message_get_response_headers(c->msg);
                    const char* ct = hdr ? soup_message_headers_get_content_type(hdr, nullptr) : nullptr;
                    std::string cts = ct ? to_lower(ct) : "";
                    if (!cts.empty() && cts.find("html") == std::string::npos && cts.find("text/") == std::string::npos && cts.find("xml") == std::string::npos) {
                        if (c->mv->on_download) c->mv->on_download(fu);
                        mini_render_html(c->mv, fu, "<h2>Download started</h2><p>" + html_escape(fu) + "</p>", false);
                    } else {
                        mini_render_html(c->mv, fu, dt ? std::string(dt, sz) : "", c->push);
                    }
                }
            }
            if (err) g_error_free(err);
            if (b) g_bytes_unref(b);
            if (c->msg) g_object_unref(c->msg);
            if (c->c) g_object_unref(c->c);
            delete c;
        }, ctx);
}
