#include "browser.hpp"
#include "live_search.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <sstream>

static std::string g_inflight_search_query;

static void cache_live_results_to_index(BrowserApp* app, const std::vector<SearchEntry>& items) {
    if (items.empty()) return;
    std::set<std::string> known;
    for (const auto& e : app->search_index.entries) known.insert(e.url);
    bool changed = false;
    for (const auto& e : items) {
        if (!known.count(e.url) && (starts_with(e.url, "http://") || starts_with(e.url, "https://"))) {
            app->search_index.entries.push_back(e);
            known.insert(e.url);
            changed = true;
        }
    }
    if (changed) save_search_index(app->search_index);
}

static void start_live_search(BrowserApp* app, const std::string& query, bool append_more) {
    std::string q = trim(query);
    if (q.empty()) return;

    std::string next_params;
    if (append_more) {
        if (app->live_state.query != q || app->live_state.next_params.empty()) return;
        next_params = app->live_state.next_params;
    } else {
        if (g_inflight_search_query == q) return;
        g_inflight_search_query = q;
    }

    fetch_live_search_async(q, next_params, app->config.searxng_url,
                            [app, q, append_more](const LiveSearchResponse& resp) {
        if (!append_more && g_inflight_search_query == q) g_inflight_search_query.clear();
        if (append_more && app->live_state.query == q) {
            std::set<std::string> seen;
            for (const auto& e : app->live_state.results) seen.insert(e.url);
            for (const auto& e : resp.results) {
                if (!seen.count(e.url)) { app->live_state.results.push_back(e); seen.insert(e.url); }
            }
            app->live_state.next_params = resp.next_params;
            if (!resp.source.empty()) app->live_state.source = resp.source;
            app->live_state.error = resp.error;
        } else {
            app->live_state.query = q;
            app->live_state.results = resp.results;
            app->live_state.next_params = resp.next_params;
            app->live_state.source = resp.source;
            app->live_state.error = resp.error;
        }
        cache_live_results_to_index(app, resp.results);

        TabSlot* cur = get_current_tab(app);
        if (!cur || cur->sleeping) return;
        if (cur->web_view) {
            const gchar* u = webkit_web_view_get_uri(cur->web_view);
            if (u && starts_with(u, "sasy://search") && trim(extract_query_param(u, "q")) == q)
                webkit_web_view_reload(cur->web_view);
        } else if (cur->mini_view) {
            if (starts_with(cur->mini_view->url, "sasy://search") &&
                trim(extract_query_param(cur->mini_view->url, "q")) == q)
                mini_reload(cur->mini_view);
        }
    });
}

static void on_index_js_finished(GObject* source_object, GAsyncResult* result, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    auto* view = WEBKIT_WEB_VIEW(source_object);
    const gchar* raw_uri = webkit_web_view_get_uri(view);
    std::string uri = raw_uri ? raw_uri : "";
    if (!starts_with(uri, "http://") && !starts_with(uri, "https://")) return;

    const gchar* ft = webkit_web_view_get_title(view);
    std::string title = ft ? ft : "", snippet, keywords;
    GError* err = nullptr;
    JSCValue* value = webkit_web_view_evaluate_javascript_finish(view, result, &err);
    if (err) g_error_free(err);
    else if (value) {
        if (jsc_value_is_string(value)) {
            gchar* str = jsc_value_to_string(value);
            if (str) {
                std::stringstream ss(str);
                std::string line;
                if (std::getline(ss, line) && !trim(line).empty()) title = line;
                if (std::getline(ss, line)) snippet = line;
                if (std::getline(ss, line)) keywords = line;
                g_free(str);
            }
        }
        g_object_unref(value);
    }
    upsert_search_entry(app->search_index, uri, title, snippet, keywords, true);
}

void index_loaded_page(BrowserApp* app, WebKitWebView* view) {
    const gchar* raw_uri = webkit_web_view_get_uri(view);
    std::string uri = raw_uri ? raw_uri : "";
    if (!starts_with(uri, "http://") && !starts_with(uri, "https://")) return;
    const gchar* t = webkit_web_view_get_title(view);
    record_history(app->user_data, uri, t ? t : uri);

    if (!app->config.js_enabled) {
        upsert_search_entry(app->search_index, uri, t ? t : uri, "", "", true);
        return;
    }
    static const char* kScript =
        "(function(){function c(s){return (s||'').replace(/[\\r\\n\\t]+/g,' ').replace(/\\s+/g,' ').trim();}"
        "var m=document.querySelector('meta[name=\"description\"]')||document.querySelector('meta[property=\"og:description\"]');"
        "var d=m?c(m.content):'',b=document.body?c(document.body.innerText).slice(0,260):'',k=document.querySelector('meta[name=\"keywords\"]');"
        "return c(document.title).slice(0,160)+'\\n'+(d||b).slice(0,260)+'\\n'+(k?c(k.content).slice(0,160):'');})()";
    webkit_web_view_evaluate_javascript(view, kScript, -1, nullptr, nullptr, nullptr, on_index_js_finished, app);
}

static void mini_nav_bar(MiniView* mv) {
    mini_append_link(mv, "Home", "sasy://home"); mini_append_text(mv, "  |  ", "muted");
    mini_append_link(mv, "Search", "sasy://search"); mini_append_text(mv, "  |  ", "muted");
    mini_append_link(mv, "Bookmarks", "sasy://bookmarks"); mini_append_text(mv, "  |  ", "muted");
    mini_append_link(mv, "History", "sasy://history"); mini_append_text(mv, "  |  ", "muted");
    mini_append_link(mv, "Downloads", "sasy://downloads"); mini_append_text(mv, "  |  ", "muted");
    mini_append_link(mv, "Settings", "sasy://settings"); mini_append_text(mv, "\n\n");
}

static void on_mini_home_btn_clicked(GtkButton* btn, gpointer) {
    auto* app = static_cast<BrowserApp*>(g_object_get_data(G_OBJECT(btn), "mb-app"));
    const char* target = static_cast<const char*>(g_object_get_data(G_OBJECT(btn), "mb-target"));
    if (app && target) navigate_current(app, target);
}

bool render_mini_internal_page(BrowserApp* app, MiniView* mv, const std::string& uri) {
    if (!app || !mv) return false;
    if (starts_with(uri, "sasy://action/")) {
        std::string act = uri.substr(std::string("sasy://action/").size());
        if (act == "theme-black") { app->config.theme = "black"; save_config(app->config, app->config_path); apply_gtk_theme(app); mini_reload(mv); return true; }
        if (act == "theme-white") { app->config.theme = "white"; save_config(app->config, app->config_path); apply_gtk_theme(app); mini_reload(mv); return true; }
        if (act == "toggle-adblock") { app->config.adblock_enabled = !app->config.adblock_enabled; save_config(app->config, app->config_path); apply_policies_all_tabs(app); mini_reload(mv); return true; }
        if (act == "toggle-auto-engine") { app->config.auto_engine = !app->config.auto_engine; save_config(app->config, app->config_path); mini_reload(mv); return true; }
        if (act == "toggle-mini-images") { app->config.mini_images = !app->config.mini_images; save_config(app->config, app->config_path); mv->load_images = app->config.mini_images; mini_reload(mv); return true; }
        if (act == "toggle-sleep") { app->config.tab_sleeping = !app->config.tab_sleeping; save_config(app->config, app->config_path); schedule_sleep_inactive_tabs(app); mini_reload(mv); return true; }
        if (act == "toggle-yt-mobile") { app->config.youtube_mobile = !app->config.youtube_mobile; save_config(app->config, app->config_path); mini_reload(mv); return true; }
        if (act == "toggle-auto-mpv") { app->config.auto_mpv_youtube = !app->config.auto_mpv_youtube; save_config(app->config, app->config_path); mini_reload(mv); return true; }
        if (act == "trim-ram") { trim_browser_ram(app, false); mini_reload(mv); return true; }
        if (act == "clear-cookies") { clear_browser_cookies(app); mini_reload(mv); return true; }
        if (act == "search-more") { start_live_search(app, app->live_state.query, true); return true; }
        if (act == "clear-index") { clear_search_index(app->search_index); mini_reload(mv); return true; }
        if (act == "clear-bookmarks") { clear_bookmarks(app->user_data); update_star_button(app); mini_reload(mv); return true; }
        if (act == "clear-history") { clear_history(app->user_data); mini_reload(mv); return true; }
        if (act == "clear-downloads") { clear_finished_downloads(app->downloads); update_dl_button(app); mini_reload(mv); return true; }
        if (act == "dl-open-folder") { open_externally(app->downloads.download_dir, false); return true; }
        if (starts_with(act, "dl-del-file?id=")) { delete_download_file(app->downloads, std::atoi(act.substr(15).c_str())); update_dl_button(app); mini_reload(mv); return true; }
        if (starts_with(act, "bm-rm?u=")) { remove_bookmark(app->user_data, url_decode(act.substr(8))); update_star_button(app); mini_reload(mv); return true; }
        if (starts_with(act, "hi-rm?u=")) { remove_history_entry(app->user_data, url_decode(act.substr(8))); mini_reload(mv); return true; }
        if (starts_with(act, "dl-pause?id=")) { pause_download(app->downloads, std::atoi(act.substr(12).c_str())); update_dl_button(app); mini_reload(mv); return true; }
        if (starts_with(act, "dl-resume?id=")) { resume_download(app->downloads, std::atoi(act.substr(13).c_str())); update_dl_button(app); mini_reload(mv); return true; }
        if (starts_with(act, "dl-cancel?id=")) { cancel_download(app->downloads, std::atoi(act.substr(13).c_str())); update_dl_button(app); mini_reload(mv); return true; }
        if (starts_with(act, "dl-rm?id=")) { remove_download(app->downloads, std::atoi(act.substr(9).c_str())); update_dl_button(app); mini_reload(mv); return true; }
        if (starts_with(act, "dl-open?p=")) { open_externally(url_decode(act.substr(10)), false); return true; }
        return false;
    }

    std::string route = parse_internal_route(uri);
    mini_clear_buffer(mv);

    if (route == "home") {
        mini_set_title(mv, "New Tab");
        gtk_text_view_set_justification(GTK_TEXT_VIEW(mv->text_view), GTK_JUSTIFY_CENTER);
        mini_append_text(mv, "\n\n\n\n\n");
        mini_append_search_bar(mv, "", "Search the web or type a URL...", [app](const std::string& q) {
            if (!q.empty()) navigate_current(app, q);
        });
        mini_append_text(mv, "\n\n\n");

        GtkWidget* grid = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
        gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
        gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);

        struct HomeBtnDef { const char* icon; const char* label; const char* url; };
        static const HomeBtnDef kBtns[] = {
            {"◎", "Search", "sasy://search"}, {"★", "Bookmarks", "sasy://bookmarks"},
            {"↺", "History", "sasy://history"}, {"↓", "Downloads", "sasy://downloads"},
            {"⚙", "Settings", "sasy://settings"}, {"☺", "Account", "sasy://account"},
        };
        for (int i = 0; i < 6; ++i) {
            GtkWidget* btn = gtk_button_new();
            gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
            gtk_style_context_add_class(gtk_widget_get_style_context(btn), "home-tile-btn");
            gtk_widget_set_size_request(btn, 134, 80);
            GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
            GtkWidget* ico = gtk_label_new(kBtns[i].icon);
            gtk_style_context_add_class(gtk_widget_get_style_context(ico), "home-tile-ico");
            GtkWidget* lbl = gtk_label_new(kBtns[i].label);
            gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "home-tile-lbl");
            gtk_box_pack_start(GTK_BOX(vbox), ico, TRUE, TRUE, 0);
            gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 0);
            gtk_container_add(GTK_CONTAINER(btn), vbox);
            g_object_set_data(G_OBJECT(btn), "mb-app", app);
            g_object_set_data(G_OBJECT(btn), "mb-target", const_cast<char*>(kBtns[i].url));
            g_signal_connect(btn, "clicked", G_CALLBACK(on_mini_home_btn_clicked), nullptr);
            gtk_grid_attach(GTK_GRID(grid), btn, i % 3, i / 3, 1, 1);
        }
        insert_widget_at_end(mv, grid);
        return true;
    }

    if (route == "search") {
        std::string query = trim(extract_query_param(uri, "q"));
        if (!query.empty() && app->live_state.query != query) start_live_search(app, query, false);
        mini_set_title(mv, query.empty() ? "MySearch" : (query + " - MySearch"));
        mini_append_text(mv, "MySearch\n", "h1"); mini_nav_bar(mv);
        mini_append_search_bar(mv, query, "Search live web + SQLite index...", [app](const std::string& q) {
            app->live_state = LiveSearchViewState{};
            navigate_current(app, q.empty() ? "sasy://search" : "sasy://search?q=" + url_encode(q));
        });
        mini_append_text(mv, "\n\n");
        auto local = run_search(app->search_index, query);
        std::set<std::string> seen;
        auto print_item = [&](const SearchEntry& e, const std::string& badge) {
            if (seen.count(e.url)) return;
            seen.insert(e.url);
            mini_append_link(mv, e.title, e.url);
            mini_append_text(mv, "\n" + e.url + "\n", "muted");
            if (!e.snippet.empty()) mini_append_text(mv, e.snippet + "\n");
            mini_append_text(mv, "[" + badge + "]\n\n", "muted");
        };
        for (const auto& r : local) print_item(r.entry, "Local | Visits: " + std::to_string(r.entry.visits));
        if (!query.empty() && app->live_state.query == query) {
            for (const auto& e : app->live_state.results) print_item(e, app->live_state.source.empty() ? "Live Web" : app->live_state.source);
            if (!app->live_state.next_params.empty()) { mini_append_link(mv, "[ Load More Pages ]", "sasy://action/search-more"); mini_append_text(mv, "\n"); }
        }
        return true;
    }

    if (route == "bookmarks") {
        std::string q = trim(extract_query_param(uri, "q"));
        auto list = search_bookmarks(app->user_data, q);
        mini_set_title(mv, "Bookmarks");
        mini_append_text(mv, "Bookmarks (" + std::to_string(list.size()) + ")\n", "h1"); mini_nav_bar(mv);
        mini_append_search_bar(mv, q, "Filter bookmarks...", [app](const std::string& s) {
            navigate_current(app, s.empty() ? "sasy://bookmarks" : "sasy://bookmarks?q=" + url_encode(s));
        });
        mini_append_text(mv, "\n\n");
        if (list.empty()) mini_append_text(mv, "No bookmarks matched.\n", "muted");
        else {
            mini_append_link(mv, "[ Clear All Bookmarks ]", "sasy://action/clear-bookmarks"); mini_append_text(mv, "\n\n");
            for (const auto& b : list) {
                mini_append_link(mv, b.title, b.url);
                mini_append_text(mv, "\n" + b.url + "  ", "muted");
                mini_append_link(mv, "[Remove]", "sasy://action/bm-rm?u=" + url_encode(b.url));
                mini_append_text(mv, "\n\n");
            }
        }
        return true;
    }

    if (route == "history") {
        std::string q = trim(extract_query_param(uri, "q"));
        auto list = search_history(app->user_data, q);
        mini_set_title(mv, "History");
        mini_append_text(mv, "History (" + std::to_string(list.size()) + ")\n", "h1"); mini_nav_bar(mv);
        mini_append_search_bar(mv, q, "Search history...", [app](const std::string& s) {
            navigate_current(app, s.empty() ? "sasy://history" : "sasy://history?q=" + url_encode(s));
        });
        mini_append_text(mv, "\n\n");
        if (list.empty()) mini_append_text(mv, "No history matched.\n", "muted");
        else {
            mini_append_link(mv, "[ Clear History ]", "sasy://action/clear-history"); mini_append_text(mv, "\n\n");
            for (const auto& h : list) {
                mini_append_link(mv, h.title, h.url);
                mini_append_text(mv, "\n" + format_timestamp(h.visited_at) + "  •  Visits: " + std::to_string(h.visits) + "  •  " + h.url + "  ", "muted");
                mini_append_link(mv, "[Remove]", "sasy://action/hi-rm?u=" + url_encode(h.url));
                mini_append_text(mv, "\n\n");
            }
        }
        return true;
    }

    if (route == "downloads") {
        mini_set_title(mv, "Downloads");
        mini_append_text(mv, "Downloads\n", "h1"); mini_nav_bar(mv);
        mini_append_text(mv, "Folder: " + app->downloads.download_dir + "\n\n", "muted");
        mini_append_search_bar(mv, "", "Paste file URL to download...", [app, mv](const std::string& u) {
            if (!u.empty()) { start_download(app->downloads, u); update_dl_button(app); mini_reload(mv); }
        });
        mini_append_text(mv, "\n\n"); mini_append_link(mv, "[ Clear Finished ]", "sasy://action/clear-downloads"); mini_append_text(mv, "\n\n");
        mini_append_text(mv, "   "); mini_append_link(mv, "[ Open Folder ]", "sasy://action/dl-open-folder");
        if (app->downloads.items.empty()) mini_append_text(mv, "No downloads yet.\n", "muted");
        for (const auto* d : app->downloads.items) {
            std::string sid = std::to_string(d->id);
            mini_append_text(mv, d->filename + "\n", "h3");
            mini_append_text(mv, download_status_label(d->status) + "  •  " + format_bytes(d->received_bytes) +
                                 (d->total_bytes > 0 ? " / " + format_bytes(d->total_bytes) : "") +
                                 (d->error.empty() ? "" : "  •  " + d->error) + "\n" + d->dest_path + "\n", "muted");
            if (d->status == DownloadStatus::Running) {
                mini_append_link(mv, "[Pause]", "sasy://action/dl-pause?id=" + sid); mini_append_text(mv, "  ");
                mini_append_link(mv, "[Cancel]", "sasy://action/dl-cancel?id=" + sid);
            } else if (d->status == DownloadStatus::Paused || d->status == DownloadStatus::Failed || d->status == DownloadStatus::Cancelled) {
                mini_append_link(mv, "[Resume]", "sasy://action/dl-resume?id=" + sid);
            } else if (d->status == DownloadStatus::Done) {
                mini_append_link(mv, "[Open]", "sasy://action/dl-open?p=" + url_encode(d->dest_path));
            }
            mini_append_text(mv, "  "); mini_append_link(mv, "[Remove]", "sasy://action/dl-rm?id=" + sid); mini_append_text(mv, "\n\n");
            mini_append_text(mv, "  "); mini_append_link(mv, "[Delete File]", "sasy://action/dl-del-file?id=" + sid);
        }
        return true;
    }

    if (route == "settings") {
        MemoryStats mem = get_memory_stats();
        mini_set_title(mv, "Settings");
        mini_append_text(mv, "Settings — MiniEngine\n", "h1"); mini_nav_bar(mv);
        mini_append_link(mv, "[ Full Settings (WebKit) ]", "sasy://action/open-webkit"); mini_append_text(mv, "   ");
        mini_append_link(mv, "[ Trim RAM ]", "sasy://action/trim-ram"); mini_append_text(mv, "   ");
        mini_append_link(mv, "[ Clear Cookies ]", "sasy://action/clear-cookies");
        mini_append_text(mv, "\n\nReal PSS: " + std::to_string(mem.total_mb) + " MB (UI: " +
                             std::to_string(mem.ui_mb) + " MB, WebKit: " + std::to_string(mem.webkit_mb) + " MB)\n\n");
        mini_append_text(mv, "  Theme: " + std::string(is_light_theme(app->config) ? "White" : "Black") + " -> ");
        mini_append_link(mv, "Black", "sasy://action/theme-black"); mini_append_text(mv, " | ");
        mini_append_link(mv, "White", "sasy://action/theme-white");
        mini_append_text(mv, "\n  Auto-Engine: " + std::string(app->config.auto_engine ? "ON" : "OFF") + " -> ");
        mini_append_link(mv, "Toggle", "sasy://action/toggle-auto-engine");
        mini_append_text(mv, "\n  Mini Images: " + std::string(app->config.mini_images ? "ON" : "OFF") + " -> ");
        mini_append_link(mv, "Toggle", "sasy://action/toggle-mini-images");
        mini_append_text(mv, "\n  Adblock: " + std::string(app->config.adblock_enabled ? "ON" : "OFF") + " -> ");
        mini_append_link(mv, "Toggle", "sasy://action/toggle-adblock");
        mini_append_text(mv, "\n  Tab Sleep: " + std::string(app->config.tab_sleeping ? "ON" : "OFF") + " -> ");
        mini_append_link(mv, "Toggle", "sasy://action/toggle-sleep");
        mini_append_text(mv, "\n  YouTube Mobile: " + std::string(app->config.youtube_mobile ? "ON" : "OFF") + " -> ");
        mini_append_link(mv, "Toggle", "sasy://action/toggle-yt-mobile");
        mini_append_text(mv, "\n  Auto-mpv YouTube: " + std::string(app->config.auto_mpv_youtube ? "ON" : "OFF") + " -> ");
        mini_append_link(mv, "Toggle", "sasy://action/toggle-auto-mpv");
        mini_append_text(mv, "\n  Zoom: " + std::to_string(app->zoom_pct) + "%  (Ctrl+ / Ctrl- / Ctrl+0)\n");
        return true;
    }

    if (route == "account") {
        mini_set_title(mv, "Account");
        mini_append_text(mv, "Local Account\n", "h1"); mini_nav_bar(mv);
        mini_append_text(mv, "  Name: " + app->config.account_name + "\n  Email: " +
                             (app->config.account_email.empty() ? "(none)" : app->config.account_email) +
                             "\n  PIN: " + (app->config.pin_hash.empty() ? "Off" : "Enabled") + "\n\n");
        mini_append_link(mv, "[ Edit in WebKit ]", "sasy://action/open-webkit");
        return true;
    }

    mini_set_title(mv, "Not Found"); mini_append_text(mv, "Not Found: " + uri + "\n", "h2");
    mini_append_link(mv, "Home", "sasy://home");
    return true;
}

static std::string render_cookies_html(const BrowserApp* app) {
    bool light = is_light_theme(app->config);
    std::string bg = light ? "#f4f6f9" : "#0b0b0d", card = light ? "#ffffff" : "#16161a";
    std::string fg = light ? "#202124" : "#f1f3f4", muted = light ? "#5f6368" : "#9aa0a6";
    std::string acc = light ? "#1a73e8" : "#8ab4f8", bdr = light ? "#d8dde4" : "#2e2e36";
    std::string items;
    if (app->cookie_domains.empty()) {
        items = "<p style='color:" + muted + "'>No stored WebKit cookies loaded. Click Refresh to scan.</p>";
    } else {
        for (const auto& d : app->cookie_domains) {
            std::string ed = html_escape(d);
            items += "<div style='display:flex;justify-content:space-between;align-items:center;padding:10px 0;border-bottom:1px solid " + bdr + "'>"
                     "<span>" + ed + "</span>"
                     "<button data-d='" + ed + "' onclick=\"send('cookie_delete_domain',{domain:this.dataset.d})\">Delete</button></div>";
        }
    }
    return "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Cookies</title><style>"
           "body{margin:0;background:" + bg + ";color:" + fg + ";font-family:sans-serif}"
           ".w{max-width:760px;margin:28px auto;padding:0 20px}"
           ".c{background:" + card + ";border:1px solid " + bdr + ";border-radius:18px;padding:22px}"
           "button{padding:7px 14px;border:none;border-radius:999px;background:" + acc + ";color:" + bg + ";font-weight:600;cursor:pointer;margin-right:6px}"
           "a{color:" + acc + ";text-decoration:none;margin-right:12px}</style></head><body><div class='w'>"
           "<p><a href='sasy://home'>Home</a><a href='sasy://settings'>Settings</a></p>"
           "<div class='c'><h2 style='margin-top:0'>Cookies by Domain (" + std::to_string(app->cookie_domains.size()) + ")</h2>"
           "<p><button onclick=\"send('cookies_refresh')\">Refresh</button>"
           "<button onclick=\"send('clear_cookies')\">Clear All Cookies</button></p>" + items + "</div></div>"
           "<script>function send(a,p){var s=['action='+encodeURIComponent(a)];if(p)Object.keys(p).forEach(function(k){"
           "s.push(encodeURIComponent(k)+'='+encodeURIComponent(p[k]));});window.webkit.messageHandlers.sasy.postMessage(s.join('&'));}</script>"
           "</body></html>";
}

static void reload_if_on_cookies(BrowserApp* app) {
    WebKitWebView* v = get_current_webview(app);
    if (!v) return;
    const gchar* u = webkit_web_view_get_uri(v);
    if (u && starts_with(u, "sasy://cookies")) webkit_web_view_reload(v);
}

void on_mybrowser_scheme(WebKitURISchemeRequest* request, gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    const gchar* raw_uri = webkit_uri_scheme_request_get_uri(request);
    std::string uri = raw_uri ? raw_uri : "";
    if (parse_internal_route(uri) == "logo.png" || parse_internal_route(uri) == "logo") {
        std::string lp;
        if (g_file_test("data/logo.png", G_FILE_TEST_EXISTS)) lp = "data/logo.png";
        else if (g_file_test("data/logo.jpg", G_FILE_TEST_EXISTS)) lp = "data/logo.jpg";
        else {
            std::string hlp = std::string(g_get_home_dir()) + "/sasy-browser/data/logo.png";
            if (g_file_test(hlp.c_str(), G_FILE_TEST_EXISTS)) lp = hlp;
        }

        gchar* img_data = nullptr;
        gsize img_len = 0;
        if (!lp.empty() && g_file_get_contents(lp.c_str(), &img_data, &img_len, nullptr)) {
            GInputStream* stream = g_memory_input_stream_new_from_data(img_data, static_cast<gssize>(img_len), g_free);
            webkit_uri_scheme_request_finish(request, stream, static_cast<gssize>(img_len), "image/png");
            g_object_unref(stream);
            return;
        }
    }
    if (parse_internal_route(uri) == "cookies") {
        std::string ch = render_cookies_html(app);
        GInputStream* cs = g_memory_input_stream_new_from_data(g_strdup(ch.c_str()), static_cast<gssize>(ch.size()), g_free);
        webkit_uri_scheme_request_finish(request, cs, static_cast<gssize>(ch.size()), "text/html; charset=utf-8");
        g_object_unref(cs); return;
    }
    if (parse_internal_route(uri) == "search") {
        std::string q = trim(extract_query_param(uri, "q"));
        if (!q.empty() && app->live_state.query != q) start_live_search(app, q, false);
    }
    std::string html = render_internal_page(
        app->config, app->search_index, app->user_data, app->downloads, app->live_state, app->config_path, uri);
    GInputStream* stream = g_memory_input_stream_new_from_data(g_strdup(html.c_str()), static_cast<gssize>(html.size()), g_free);
    webkit_uri_scheme_request_finish(request, stream, static_cast<gssize>(html.size()), "text/html; charset=utf-8");
    g_object_unref(stream);
}

void on_ext_script_message(WebKitUserContentManager*, WebKitJavascriptResult* js_result, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !slot->web_view) return;
    const gchar* cur = webkit_web_view_get_uri(slot->web_view);
    if (!cur || (!starts_with(cur, "http://") && !starts_with(cur, "https://"))) return;
    JSCValue* value = webkit_javascript_result_get_js_value(js_result);
    if (!value || !jsc_value_is_string(value)) return;
    gchar* raw = jsc_value_to_string(value);
    if (!raw) return;
    auto p = parse_kv_payload(raw); g_free(raw);
    std::string a = p["a"];
    if (a == "open" && (starts_with(p["u"], "http://") || starts_with(p["u"], "https://"))) {
        create_tab(slot->app, p["u"], nullptr, slot->incognito);
    } else if (!slot->incognito && a == "set") {
        ext_storage_set(slot->app->db, p["e"], p["k"], p["v"]);
    } else if (!slot->incognito && a == "rm") {
        ext_storage_remove(slot->app->db, p["e"], p["k"]);
    }
}

void on_script_message(WebKitUserContentManager*, WebKitJavascriptResult* js_result, gpointer user_data) {
    auto* slot = static_cast<TabSlot*>(user_data);
    if (!slot || !slot->app || !slot->web_view) return;
    BrowserApp* app = slot->app; WebKitWebView* view = slot->web_view;
    const gchar* cur = webkit_web_view_get_uri(view);
    if (!cur || !starts_with(cur, "sasy://")) return;

    JSCValue* value = webkit_javascript_result_get_js_value(js_result);
    if (!value || !jsc_value_is_string(value)) return;
    gchar* raw = jsc_value_to_string(value);
    if (!raw) return;
    auto p = parse_kv_payload(raw);
    g_free(raw);
    std::string act = p["action"];

    if (act == "navigate") { navigate_current(app, p["url"]); return; }
    if (act == "search_local") {
        std::string q = trim(p["q"]); app->live_state = LiveSearchViewState{};
        navigate_current(app, q.empty() ? "sasy://search" : "sasy://search?q=" + url_encode(q)); return;
    }
    if (act == "search_bookmarks") { std::string q = trim(p["q"]); navigate_current(app, q.empty() ? "sasy://bookmarks" : "sasy://bookmarks?q=" + url_encode(q)); return; }
    if (act == "search_history") { std::string q = trim(p["q"]); navigate_current(app, q.empty() ? "sasy://history" : "sasy://history?q=" + url_encode(q)); return; }
    if (act == "search_more") { std::string q = trim(extract_query_param(cur, "q")); if (!q.empty()) { show_js_toast(view, "Loading more..."); start_live_search(app, q, true); } return; }
    if (act == "open_ext") { open_externally(p["url"], true); return; }
    if (act == "bookmark_add") { add_or_update_bookmark(app->user_data, p["url"], p["title"]); update_star_button(app); webkit_web_view_reload(view); return; }
    if (act == "bookmark_remove") { remove_bookmark(app->user_data, p["url"]); update_star_button(app); webkit_web_view_reload(view); return; }
    if (act == "bookmarks_clear") { clear_bookmarks(app->user_data); update_star_button(app); webkit_web_view_reload(view); return; }
    if (act == "history_remove") { remove_history_entry(app->user_data, p["url"]); webkit_web_view_reload(view); return; }
    if (act == "history_clear") { clear_history(app->user_data); webkit_web_view_reload(view); return; }
    if (act == "dl_start") { if (start_download(app->downloads, p["url"]) < 0) show_js_toast(view, "Invalid URL.", true); else { update_dl_button(app); webkit_web_view_reload(view); } return; }
    if (act == "dl_pause") { pause_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_resume") { resume_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_cancel") { cancel_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_remove") { remove_download(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_clear") { clear_finished_downloads(app->downloads); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "dl_open") { open_externally(p["path"], false); return; }
    if (act == "dl_open_folder") { open_externally(app->downloads.download_dir, false); return; }
    if (act == "dl_delete_file") { delete_download_file(app->downloads, std::atoi(p["id"].c_str())); update_dl_button(app); webkit_web_view_reload(view); return; }
    if (act == "cookies_refresh") { refresh_cookie_domains(app, [app]() { reload_if_on_cookies(app); }); return; }
    if (act == "cookie_delete_domain") { delete_domain_cookies(app, p["domain"], [app]() { reload_if_on_cookies(app); }); return; }
    if (act == "trim_ram") { trim_browser_ram(app, false); webkit_web_view_reload(view); return; }
    if (act == "clear_cookies") { clear_browser_cookies(app); show_js_toast(view, "Cookies cleared!"); return; }
    if (act == "index_remove") { remove_search_entry(app->search_index, p["url"]); webkit_web_view_reload(view); return; }
    if (act == "save_settings") {
        bool old_l = is_light_theme(app->config), old_c = app->config.viewport_culling, old_m = app->config.lite_mode;
        int old_b = app->config.overscan_px;
        app->config.search_engine = p["search_engine"];
        app->config.custom_search = trim(p["custom_search"]);
        app->config.searxng_url = trim(p["searxng_url"]);
        std::string nh = trim(p["home_url"]);
        app->config.home_url = nh.empty() ? "sasy://home" : normalize_url(nh, app->config);
        app->config.theme = (p["theme"] == "white") ? "white" : "black";
        app->config.mini_domains = trim(p["mini_domains"]);
        app->config.web_domains = trim(p["web_domains"]);
        app->config.auto_engine = (p["auto_engine"] == "1");
        app->config.mini_images = (p["mini_images"] == "1");
        app->config.tab_sleeping = (p["tab_sleeping"] == "1");
        app->config.adblock_enabled = (p["adblock_enabled"] == "1");
        app->config.viewport_culling = (p["viewport_culling"] == "1");
        app->config.js_enabled = (p["js_enabled"] == "1");
        app->config.low_ram_jit = (p["low_ram_jit"] == "1");
        app->config.youtube_mobile = (p["youtube_mobile"] == "1");
        app->config.auto_mpv_youtube = (p["auto_mpv_youtube"] == "1");
        bool want_m = (p["lite_mode"] == "1");
        int pb = std::atoi(p["overscan_px"].c_str());
        if (pb > 0) app->config.overscan_px = std::clamp(pb, 200, 3000);
        save_config(app->config, app->config_path);
        apply_gtk_theme(app);
        schedule_sleep_inactive_tabs(app);
        if (want_m != old_m) { switch_current_tab_engine(app, want_m); return; }
        if (old_l != is_light_theme(app->config) || old_c != app->config.viewport_culling || old_b != app->config.overscan_px)
            webkit_web_view_reload(view);
        else show_js_toast(view, "Settings saved!");
        return;
    }
    if (act == "save_account") {
        std::string n = trim(p["name"]); app->config.account_name = n.empty() ? "Guest" : n;
        app->config.account_email = trim(p["email"]); app->config.account_bio = trim(p["bio"]);
        app->config.avatar_color = safe_color(p["avatar_color"]); save_config(app->config, app->config_path);
        webkit_web_view_reload(view); return;
    }
    if (act == "set_pin") {
        if (p["pin"].size() < 4) { show_js_toast(view, "PIN must be at least 4 chars.", true); return; }
        app->config.pin_salt = generate_salt(); app->config.pin_hash = compute_pin_hash(app->config.pin_salt, p["pin"]);
        save_config(app->config, app->config_path); webkit_web_view_reload(view); return;
    }
    if (act == "clear_pin") { app->config.pin_salt.clear(); app->config.pin_hash.clear(); save_config(app->config, app->config_path); webkit_web_view_reload(view); return; }
    if (act == "sign_in") {
        if (!app->config.pin_hash.empty() && compute_pin_hash(app->config.pin_salt, p["pin"]) != app->config.pin_hash) { show_js_toast(view, "Wrong PIN.", true); return; }
        app->config.signed_in = true; save_config(app->config, app->config_path); webkit_web_view_reload(view); return;
    }
    if (act == "sign_out") { app->config.signed_in = false; save_config(app->config, app->config_path); webkit_web_view_reload(view); return; }
    if (act == "save_password") {
        std::string m = app->config.pin_hash.empty() ? "default_master_key" : app->config.pin_hash;
        save_login(app->db, m, get_origin_from_url(p["origin"]), p["username"], p["password"]);
        webkit_web_view_reload(view); return;
    }
    if (act == "delete_password") {
        delete_login(app->db, p["origin"], p["username"]);
        webkit_web_view_reload(view); return;
    }
    if (act == "clear_passwords") {
        clear_all_logins(app->db);
        webkit_web_view_reload(view); return;
    }
    if (act == "reset_account") {
        app->config.account_name = "Guest"; app->config.account_email.clear(); app->config.account_bio.clear();
        app->config.pin_salt.clear(); app->config.pin_hash.clear(); app->config.signed_in = true;
        save_config(app->config, app->config_path); webkit_web_view_reload(view);
    }
}
