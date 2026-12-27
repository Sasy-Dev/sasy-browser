#include <algorithm>
#include "browser.hpp"
#include "utils.hpp"

void show_js_toast(WebKitWebView* view, const std::string& msg, bool is_err) {
    if (!view) return;
    std::string script = "showToast('" + js_escape(msg) + "', " + (is_err ? "true" : "false") + ");";
    webkit_web_view_evaluate_javascript(view, script.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
}

void apply_webview_background(const BrowserApp* app, WebKitWebView* view) {
    if (!view) return;
    GdkRGBA bg = is_light_theme(app->config)
        ? GdkRGBA{0.957, 0.965, 0.976, 1.0}
        : GdkRGBA{0.043, 0.043, 0.051, 1.0};
    webkit_web_view_set_background_color(view, &bg);
}

void update_lite_button(BrowserApp* app) {
    if (!app->lite_btn) return;
    gtk_button_set_label(GTK_BUTTON(app->lite_btn), app->config.lite_mode ? "Mini" : "Web");
    GtkStyleContext* sc = gtk_widget_get_style_context(app->lite_btn);
    if (app->config.lite_mode) gtk_style_context_add_class(sc, "lite-on");
    else gtk_style_context_remove_class(sc, "lite-on");
}

void update_star_button(BrowserApp* app) {
    if (!app->star_btn) return;
    TabSlot* slot = get_current_tab(app);
    bool bm = slot && is_bookmarked(app->user_data, slot->url);
    gtk_button_set_label(GTK_BUTTON(app->star_btn), bm ? "★" : "☆");
    GtkStyleContext* sc = gtk_widget_get_style_context(app->star_btn);
    if (bm) gtk_style_context_add_class(sc, "star-on");
    else gtk_style_context_remove_class(sc, "star-on");
}

void update_dl_button(BrowserApp* app) {
    if (!app->dl_btn) return;
    int active = 0;
    for (const auto* d : app->downloads.items) {
        if (d->status == DownloadStatus::Running) active++;
    }
    std::string label = active > 0 ? ("↓" + std::to_string(active)) : "↓";
    gtk_button_set_label(GTK_BUTTON(app->dl_btn), label.c_str());
}

void update_ram_button(BrowserApp* app) {
    if (!app->ram_btn) return;
    MemoryStats mem = get_memory_stats();
    gtk_button_set_label(GTK_BUTTON(app->ram_btn), (std::to_string(mem.total_mb) + "M").c_str());
    std::string tip = "Real PSS: " + std::to_string(mem.total_mb) + " MB (UI: " +
                      std::to_string(mem.ui_mb) + " MB, WebKit: " +
                      std::to_string(mem.webkit_mb) + " MB in " +
                      std::to_string(mem.helper_count) + " helpers)\nClick to trim RAM";
    gtk_widget_set_tooltip_text(app->ram_btn, tip.c_str());
}

gboolean on_ram_timer(gpointer user_data) {
    auto* app = static_cast<BrowserApp*>(user_data);
    update_ram_button(app);
    update_dl_button(app);
    return G_SOURCE_CONTINUE;
}

void apply_ucm_policies(const BrowserApp* app, WebKitUserContentManager* ucm) {
    if (!ucm) return;
    apply_content_filters(app->filters, ucm, app->config.adblock_enabled, false);
    inject_enabled_extensions(ucm, const_cast<AppDatabase&>(app->db));
    webkit_user_content_manager_remove_all_scripts(ucm);
    webkit_user_content_manager_remove_all_style_sheets(ucm);
    if (!app->config.viewport_culling) return;

    static const gchar* const kExt[] = { "http://*/*", "https://*/*", nullptr };
    static const char* kCss = "article,section,footer,ytd-rich-item-renderer,ytd-video-renderer,ytd-compact-video-renderer,ytd-comment-thread-renderer,ytm-video-with-context-renderer,ytm-rich-item-renderer{content-visibility:auto;contain-intrinsic-size:auto 320px;}\n";
    WebKitUserStyleSheet* sheet = webkit_user_style_sheet_new(
        kCss, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_STYLE_LEVEL_USER, kExt, nullptr);
    webkit_user_content_manager_add_style_sheet(ucm, sheet);
    webkit_user_style_sheet_unref(sheet);

    std::string js =
        "(function(){if(window.__mbC)return;window.__mbC=1;"
        "var B='data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///ywAAAAAAQABAAACAUwAOw==';"
        "var M='" + std::to_string(app->config.overscan_px) + "px 0px';"
        "if(!('IntersectionObserver' in window))return;"
        "var ib=new IntersectionObserver(function(es){for(var i=0;i<es.length;i++)"
        "es[i].target.style.contentVisibility=es[i].isIntersecting?'visible':'auto';},{rootMargin:M});"
        "document.querySelectorAll('article,section,footer,ytd-rich-item-renderer,ytd-video-renderer,ytd-compact-video-renderer,ytd-comment-thread-renderer,ytm-video-with-context-renderer,ytm-rich-item-renderer').forEach(function(x){ib.observe(x);});"
        "var ii=new IntersectionObserver(function(es){for(var j=0;j<es.length;j++){"
        "var e=es[j],g=e.target;if(e.isIntersecting){if(g.dataset.mbS){g.src=g.dataset.mbS;delete g.dataset.mbS;}"
        "if(g.dataset.mbSs){g.srcset=g.dataset.mbSs;delete g.dataset.mbSs;}}"
        "else{var r=g.getBoundingClientRect();if(g.src&&g.src.indexOf('data:')!==0&&(r.width>=64||r.height>=64)){"
        "if(r.width>0&&r.height>0){g.style.minWidth=Math.round(r.width)+'px';g.style.minHeight=Math.round(r.height)+'px';}"
        "g.dataset.mbS=g.src;if(g.srcset){g.dataset.mbSs=g.srcset;g.removeAttribute('srcset');}g.src=B;}}}},{rootMargin:M});"
        "document.querySelectorAll('img').forEach(function(g){if(!g.loading)g.loading='lazy';g.decoding='async';ii.observe(g);});"
        "})();";
    WebKitUserScript* sc = webkit_user_script_new(
        js.c_str(), WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, kExt, nullptr);
    webkit_user_content_manager_add_script(ucm, sc);
    webkit_user_script_unref(sc);
}

void apply_js_policy_for_view(const BrowserApp* app, WebKitWebView* view) {
    if (!view) return;
    const gchar* uri = webkit_web_view_get_uri(view);
    bool enable_js = (uri && starts_with(uri, "sasy://")) || app->config.js_enabled;
    webkit_settings_set_enable_javascript(webkit_web_view_get_settings(view), enable_js ? TRUE : FALSE);
}

void apply_policies_all_tabs(const BrowserApp* app) {
    const bool light = is_light_theme(app->config);
    for (TabSlot* slot : app->tabs) {
        if (slot->sleeping) continue;
        if (slot->web_view) {
            apply_js_policy_for_view(app, slot->web_view);
            apply_ucm_policies(app, webkit_web_view_get_user_content_manager(slot->web_view));
            apply_webview_background(app, slot->web_view);
        }
        if (slot->mini_view) {
            mini_set_theme(slot->mini_view, light);
            mini_set_zoom(slot->mini_view, app->zoom_pct);
        }
    }
}

void apply_gtk_theme(BrowserApp* app) {
    if (!app->css_provider) return;
    const char* css = is_light_theme(app->config)
        ? R"CSS(
window, notebook, scrolledwindow { background-color: #f4f6f9; color: #202124; }
.tab-strip { background-color: #dde1e7; padding: 7px 10px 0 10px; }
.tab-pill { background-color: transparent; border-radius: 11px 11px 0 0; padding: 5px 7px 5px 12px; margin-right: 3px; }
.tab-pill:hover { background-color: #e8ecf1; }
.tab-pill.tab-active { background-color: #ffffff; box-shadow: 0 -1px 4px rgba(0,0,0,0.06); }
.tab-pill.tab-incognito { border-top: 2px solid #7c3aed; }
.tab-pill button, .tab-pill label { background: transparent; border: none; color: #202124; box-shadow: none; text-shadow: none; padding: 0; font-size: 12px; }
.tab-close { border-radius: 999px; padding: 0 5px; color: #5f6368; }
.tab-close:hover { background-color: #dadce0; color: #202124; }
.nav-toolbar, .find-bar { background-color: #ffffff; border-bottom: 1px solid #d8dde4; padding: 6px 10px; }
entry.omnibox { background-color: #eef1f5; color: #202124; border: 1px solid transparent; border-radius: 20px; padding: 5px 15px; caret-color: #202124; font-size: 13px; }
entry.omnibox:focus { background-color: #ffffff; border-color: #1a73e8; box-shadow: 0 0 0 2px rgba(26,115,232,0.18); }
button.icon-btn { background: transparent; background-image: none; border: none; border-radius: 16px; color: #3c4043; padding: 5px 9px; box-shadow: none; text-shadow: none; }
button.icon-btn:hover { background-color: #e8ecf1; }
button.icon-btn:disabled { color: #b0b5ba; }
button.star-on { color: #1a73e8; }
button.lite-on { background-color: #e8f0fe; color: #1a73e8; font-weight: 700; }
button.accent-btn { background-color: #1a73e8; background-image: none; color: #ffffff; border: none; border-radius: 20px; padding: 7px 18px; font-weight: 600; box-shadow: none; }
button.home-tile-btn { background-color: #ffffff; background-image: none; border: 1px solid #d8dde4; border-radius: 16px; padding: 12px 10px; }
button.home-tile-btn:hover { background-color: #eef1f5; border-color: #1a73e8; }
label.home-tile-ico { color: #1a73e8; font-size: 20px; }
label.home-tile-lbl { color: #202124; font-size: 12px; font-weight: 600; }
frame.mini-table, frame.mini-card { border: 1px solid #d8dde4; border-radius: 12px; background-color: #ffffff; }
label.mini-th { font-weight: 700; color: #1a73e8; }
textview.mini-view, textview.mini-view text { background-color: #f4f6f9; color: #202124; }
progressbar trough { background-color: transparent; border: none; min-height: 2px; }
progressbar progress { background-color: #1a73e8; border: none; min-height: 2px; }
)CSS"
        : R"CSS(
window, notebook, scrolledwindow { background-color: #0b0b0d; color: #f1f3f4; }
.tab-strip { background-color: #000000; padding: 7px 10px 0 10px; }
.tab-pill { background-color: transparent; border-radius: 11px 11px 0 0; padding: 5px 7px 5px 12px; margin-right: 3px; }
.tab-pill:hover { background-color: #121216; }
.tab-pill.tab-active { background-color: #16161a; box-shadow: 0 -1px 4px rgba(0,0,0,0.5); }
.tab-pill.tab-incognito { border-top: 2px solid #a78bfa; }
.tab-pill button, .tab-pill label { background: transparent; border: none; color: #e8eaed; box-shadow: none; text-shadow: none; padding: 0; font-size: 12px; }
.tab-close { border-radius: 999px; padding: 0 5px; color: #9aa0a6; }
.tab-close:hover { background-color: #2f3138; color: #ffffff; }
.nav-toolbar, .find-bar { background-color: #16161a; border-bottom: 1px solid #2b2b33; padding: 6px 10px; }
entry.omnibox { background-color: #0d0d10; color: #f1f3f4; border: 1px solid #2c2c34; border-radius: 20px; padding: 5px 15px; caret-color: #f1f3f4; font-size: 13px; }
entry.omnibox:focus { background-color: #121216; border-color: #8ab4f8; box-shadow: 0 0 0 2px rgba(138,180,248,0.22); }
button.icon-btn { background: transparent; background-image: none; border: none; border-radius: 16px; color: #e8eaed; padding: 5px 9px; box-shadow: none; text-shadow: none; }
button.icon-btn:hover { background-color: #282830; }
button.icon-btn:disabled { color: #555860; }
button.star-on { color: #8ab4f8; }
button.lite-on { background-color: #1f2e47; color: #8ab4f8; font-weight: 700; }
button.accent-btn { background-color: #8ab4f8; background-image: none; color: #0b0b0d; border: none; border-radius: 20px; padding: 7px 18px; font-weight: 600; box-shadow: none; }
button.home-tile-btn { background-color: #16161a; background-image: none; border: 1px solid #2e2e36; border-radius: 16px; padding: 12px 10px; }
button.home-tile-btn:hover { background-color: #212128; border-color: #8ab4f8; }
label.home-tile-ico { color: #8ab4f8; font-size: 20px; }
label.home-tile-lbl { color: #f1f3f4; font-size: 12px; font-weight: 600; }
frame.mini-table, frame.mini-card { border: 1px solid #2e2e36; border-radius: 12px; background-color: #16161a; }
label.mini-th { font-weight: 700; color: #8ab4f8; }
textview.mini-view, textview.mini-view text { background-color: #0b0b0d; color: #f1f3f4; }
progressbar trough { background-color: transparent; border: none; min-height: 2px; }
progressbar progress { background-color: #8ab4f8; border: none; min-height: 2px; }
)CSS";
    gtk_css_provider_load_from_data(app->css_provider, css, -1, nullptr);
    apply_policies_all_tabs(app);
}

void trim_browser_ram(BrowserApp* app, bool show_toast) {
    if (app->web_context) {
        webkit_web_context_clear_cache(app->web_context);
        if (WebKitWebsiteDataManager* dm = webkit_web_context_get_website_data_manager(app->web_context))
            webkit_website_data_manager_clear(dm, WEBKIT_WEBSITE_DATA_MEMORY_CACHE, 0, nullptr, nullptr, nullptr);
    }
    if (app->incognito_context) webkit_web_context_clear_cache(app->incognito_context);
    if (app->config.tab_sleeping) {
        TabSlot* current = get_current_tab(app);
        for (TabSlot* slot : app->tabs) if (slot != current && !slot->sleeping) sleep_tab(slot);
    }
    update_ram_button(app);
    if (show_toast) {
        if (WebKitWebView* view = get_current_webview(app)) {
            MemoryStats mem = get_memory_stats();
            show_js_toast(view, "RAM trimmed! PSS: " + std::to_string(mem.total_mb) + " MB");
        }
    }
}

void clear_browser_cookies(BrowserApp* app) {
    if (app->web_context) {
        if (WebKitWebsiteDataManager* dm = webkit_web_context_get_website_data_manager(app->web_context)) {
            webkit_website_data_manager_clear(dm, WEBKIT_WEBSITE_DATA_COOKIES, 0, nullptr, nullptr, nullptr);
        }
    }
}

struct CookieFetchCtx {
    BrowserApp* app = nullptr;
    std::string target_domain;
    std::function<void()> on_done;
};

static void on_cookie_remove_done(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<CookieFetchCtx*>(user_data);
    GError* err = nullptr;
    webkit_website_data_manager_remove_finish(WEBKIT_WEBSITE_DATA_MANAGER(source), res, &err);
    if (err) g_error_free(err);
    if (ctx->app) {
        auto& cd = ctx->app->cookie_domains;
        cd.erase(std::remove(cd.begin(), cd.end(), ctx->target_domain), cd.end());
    }
    if (ctx->on_done) ctx->on_done();
    delete ctx;
}

static void on_cookie_fetch_done(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<CookieFetchCtx*>(user_data);
    auto* dm = WEBKIT_WEBSITE_DATA_MANAGER(source);
    GError* err = nullptr;
    GList* list = webkit_website_data_manager_fetch_finish(dm, res, &err);
    if (err) {
        g_error_free(err);
        if (ctx->on_done) ctx->on_done();
        delete ctx;
        return;
    }

    if (ctx->target_domain.empty()) {
        ctx->app->cookie_domains.clear();
        for (GList* l = list; l != nullptr; l = l->next) {
            auto* wd = static_cast<WebKitWebsiteData*>(l->data);
            const char* name = webkit_website_data_get_name(wd);
            if (name && *name) ctx->app->cookie_domains.emplace_back(name);
        }
        std::sort(ctx->app->cookie_domains.begin(), ctx->app->cookie_domains.end());
        g_list_free_full(list, reinterpret_cast<GDestroyNotify>(webkit_website_data_unref));
        if (ctx->on_done) ctx->on_done();
        delete ctx;
        return;
    }

    GList* to_remove = nullptr;
    for (GList* l = list; l != nullptr; l = l->next) {
        auto* wd = static_cast<WebKitWebsiteData*>(l->data);
        const char* name = webkit_website_data_get_name(wd);
        if (name && ctx->target_domain == name) {
            to_remove = g_list_prepend(to_remove, webkit_website_data_ref(wd));
        }
    }
    g_list_free_full(list, reinterpret_cast<GDestroyNotify>(webkit_website_data_unref));

    if (!to_remove) {
        if (ctx->on_done) ctx->on_done();
        delete ctx;
        return;
    }
    webkit_website_data_manager_remove(
        dm, WEBKIT_WEBSITE_DATA_COOKIES, to_remove, nullptr, on_cookie_remove_done, ctx);
    g_list_free_full(to_remove, reinterpret_cast<GDestroyNotify>(webkit_website_data_unref));
}

void refresh_cookie_domains(BrowserApp* app, std::function<void()> on_done) {
    if (!app || !app->web_context) {
        if (app) app->cookie_domains.clear();
        if (on_done) on_done();
        return;
    }
    WebKitWebsiteDataManager* dm = webkit_web_context_get_website_data_manager(app->web_context);
    if (!dm) { if (on_done) on_done(); return; }
    auto* ctx = new CookieFetchCtx{app, "", std::move(on_done)};
    webkit_website_data_manager_fetch(dm, WEBKIT_WEBSITE_DATA_COOKIES, nullptr, on_cookie_fetch_done, ctx);
}

void delete_domain_cookies(BrowserApp* app, const std::string& domain, std::function<void()> on_done) {
    if (!app || !app->web_context || domain.empty()) {
        if (on_done) on_done();
        return;
    }
    WebKitWebsiteDataManager* dm = webkit_web_context_get_website_data_manager(app->web_context);
    if (!dm) { if (on_done) on_done(); return; }
    auto* ctx = new CookieFetchCtx{app, domain, std::move(on_done)};
    webkit_website_data_manager_fetch(dm, WEBKIT_WEBSITE_DATA_COOKIES, nullptr, on_cookie_fetch_done, ctx);
}
