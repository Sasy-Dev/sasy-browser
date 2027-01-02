#include "browser.hpp"
#include "utils.hpp"
#include <algorithm>

void show_js_toast(WebKitWebView* view, const std::string& msg, bool is_err) {
    if (!view) return;
    std::string script = "if(typeof showToast==='function')showToast('" + js_escape(msg) + "'," + (is_err ? "true" : "false") + ");";
    webkit_web_view_evaluate_javascript(view, script.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
}

void apply_webview_background(const BrowserApp* app, WebKitWebView* view) {
    if (!view) return;
    GdkRGBA bg = is_light_theme(app->config)
        ? GdkRGBA{0.97, 0.98, 0.99, 1.0}
        : GdkRGBA{0.07, 0.07, 0.08, 1.0};
    webkit_web_view_set_background_color(view, &bg);
}

void update_mini_button(BrowserApp* app) {
    if (!app->mini_btn) return;
    gtk_button_set_label(GTK_BUTTON(app->mini_btn), app->config.mini_mode ? "Mini:ON" : "Mini");
    GtkStyleContext* sc = gtk_widget_get_style_context(app->mini_btn);
    if (app->config.mini_mode) gtk_style_context_add_class(sc, "lite-on");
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
    for (const auto* d : app->downloads.items) if (d->status == DownloadStatus::Running) active++;
    gtk_button_set_label(GTK_BUTTON(app->dl_btn), (active > 0 ? ("↓" + std::to_string(active)) : "↓").c_str());
}

static void apply_bing_and_engine_theme(const BrowserApp* app, WebKitUserContentManager* ucm) {
    static const gchar* const kBingOnly[] = { "https://*.bing.com/*", "http://*.bing.com/*", nullptr };
    bool light = is_light_theme(app->config);

    std::string bing_css =
        "*, *::before, *::after { animation: none !important; transition: none !important; }\n"
        "#vs_cont, .hp_news, .discover_feed, msn-feed, #b_notificationContainer, "
        ".b_sydConvCont, .hp_trivia_outer, .bottom_row, .feeds, #feed_container, #b_feed, .hp_cont_feed, .below_sbox, .mc_fgvc_u, .carousel, .hp_vid, video.hp_media { display: none !important; }\n";
    if (!light) {
        bing_css +=
            ":root { color-scheme: dark !important; }\n"
            "html, body, .hp_body, #hp_container, .hp_cont, #hp_sw_hdr, #b_header, #b_content, "
            "#b_results, #b_context, #b_footer, .b_footer, .b_algo, .b_ans, .b_top, .b_entityTP, "
            ".b_subModule, .b_rich, .b_vPanel, .b_dropdown, .sbox { "
            "background-color: #121215 !important; color: #e8eaed !important; border-color: #2c2c34 !important; }\n"
            ".b_caption, .b_caption p, .b_snippet, .b_algoSlug, .b_factrow, .b_paractl, "
            ".b_primtxt, .b_demoteText, #b_tween, .sb_count { color: #bdc1c6 !important; }\n"
            ".b_searchboxForm, #sb_form, #sb_form_q, .b_searchbox, #sw_as, .sa_as, .sa_drw, .sa_sg { "
            "background-color: #1e1f24 !important; color: #f1f3f4 !important; border-color: #35363e !important; }\n"
            ".sa_sg:hover, .sa_hv { background-color: #2a2c34 !important; }\n"
            "#b_header a, .b_scopebar a, .b_pag a { color: #bdc1c6 !important; }\n"
            "h2 a, .b_algo h2 a, .b_ans h2 a, .b_rich a, .b_ans a { color: #8ab4f8 !important; }\n"
            ".b_attribution cite, .b_attribution cite a { color: #81c995 !important; }\n"
            ".b_pag a.sb_pagS { background-color: #8ab4f8 !important; color: #0b0b0d !important; }\n";
    }
    WebKitUserStyleSheet* bs = webkit_user_style_sheet_new(
        bing_css.c_str(), WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_STYLE_LEVEL_USER, kBingOnly, nullptr);
    webkit_user_content_manager_add_style_sheet(ucm, bs);
    webkit_user_style_sheet_unref(bs);

    static const char* kCap720Js =
        "(function(){if(window.__sasy720)return;window.__sasy720=1;"
        "var d=document;"
        "try{" 
        "  Object.defineProperty(window,'devicePixelRatio',{get:function(){return 1.0;}});"
        "  Object.defineProperty(screen,'width',{get:function(){return d.fullscreenElement?window.outerWidth:Math.min(window.innerWidth,1280);}});"
        "  Object.defineProperty(screen,'height',{get:function(){return d.fullscreenElement?window.outerHeight:Math.min(window.innerHeight,720);}});"
        "}catch(e){}"
        "function capImgs(){if(d.fullscreenElement)return;"
        "  d.querySelectorAll('#bgDiv, .hp_media, .img_cont img, .hp_sw_hdr').forEach(function(el){el.style.maxHeight='720px';el.style.maxWidth='1280px';});"
        "}"
        "d.addEventListener('DOMContentLoaded',capImgs);setInterval(capImgs,2500);"
        "})();";
    WebKitUserScript* c720 = webkit_user_script_new(kCap720Js, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, nullptr, nullptr);
    webkit_user_content_manager_add_script(ucm, c720); webkit_user_script_unref(c720);
    static const char* kBingJs =
        "(function(){if(window.__sasyBL)return;window.__sasyBL=1;"
        "function trimB(){document.querySelectorAll('video').forEach(function(v){v.pause();v.removeAttribute('src');v.load();});"
        "document.querySelectorAll('img').forEach(function(g){if(!g.loading)g.loading='lazy';g.decoding='async';});}"
        "trimB();setTimeout(trimB,1200);})();";
    WebKitUserScript* bsc = webkit_user_script_new(
        kBingJs, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, kBingOnly, nullptr);
    webkit_user_content_manager_add_script(ucm, bsc);
    webkit_user_script_unref(bsc);
}

void apply_ucm_policies(const BrowserApp* app, WebKitUserContentManager* ucm) {
    if (!ucm) return;
    apply_content_filters(app->filters, ucm, app->config.adblock_enabled, app->config.mini_mode);
    webkit_user_content_manager_remove_all_scripts(ucm);
    webkit_user_content_manager_remove_all_style_sheets(ucm);
    inject_enabled_extensions(ucm, const_cast<AppDatabase&>(app->db));
    apply_bing_and_engine_theme(app, ucm);
    apply_bing_and_engine_theme(app, ucm);
    std::map<std::string, std::string> zap_map;
    for (const auto& z : list_zapped_elements(const_cast<AppDatabase&>(app->db))) {
        if (!zap_map[z.domain].empty()) zap_map[z.domain] += ", ";
        zap_map[z.domain] += z.selector;
    }
    for (const auto& kv : zap_map) {
        std::string zcss = kv.second + " { display: none !important; }\n";
        std::string p1 = "https://" + kv.first + "/*", p2 = "https://*." + kv.first + "/*";
        std::string p3 = "http://" + kv.first + "/*",  p4 = "http://*." + kv.first + "/*";
        const gchar* allow[] = { p1.c_str(), p2.c_str(), p3.c_str(), p4.c_str(), nullptr };
        WebKitUserStyleSheet* zs = webkit_user_style_sheet_new(zcss.c_str(), WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_STYLE_LEVEL_USER, allow, nullptr);
        webkit_user_content_manager_add_style_sheet(ucm, zs); webkit_user_style_sheet_unref(zs);
    }

    if (!app->config.mini_mode) return;

    static const gchar* const kExt[] = { "http://*/*", "https://*/*", nullptr };
    static const char* kMiniCss =
        "*, *::before, *::after { animation: none !important; transition: none !important; "
        "box-shadow: none !important; }\n"
        "video, audio { display: none !important; }\n";
    WebKitUserStyleSheet* ms = webkit_user_style_sheet_new(
        kMiniCss, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_STYLE_LEVEL_USER, kExt, nullptr);
    webkit_user_content_manager_add_style_sheet(ucm, ms);
    webkit_user_style_sheet_unref(ms);

    static const char* kMiniJs =
        "(function(){if(window.__sasyMini)return;window.__sasyMini=1;"
        "document.querySelectorAll('video,audio').forEach(function(m){m.pause();m.removeAttribute('src');});"
        "document.querySelectorAll('img').forEach(function(g){if(!g.loading)g.loading='lazy';g.decoding='async';});})();";
    WebKitUserScript* msc = webkit_user_script_new(
        kMiniJs, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, kExt, nullptr);
    webkit_user_content_manager_add_script(ucm, msc);
    webkit_user_script_unref(msc);
}

void apply_policies_all_tabs(const BrowserApp* app) {
    for (TabSlot* slot : app->tabs) {
        if (slot->mini_view) {
            slot->mini_view->block_images = app->config.block_images;
            mini_view_set_theme(slot->mini_view, is_light_theme(app->config));
        } else if (slot->web_view) {
            WebKitUserContentManager* ucm = webkit_web_view_get_user_content_manager(slot->web_view);
            apply_ucm_policies(app, ucm);
            std::string dom = extract_domain(slot->url);
            bool wl = !dom.empty() && (is_domain_whitelisted(const_cast<AppDatabase&>(app->db), dom) || is_domain_whitelisted(const_cast<AppDatabase&>(app->db), "www." + dom));
            apply_content_filters(app->filters, ucm, app->config.adblock_enabled && !wl, app->config.mini_mode);
            apply_webview_background(app, slot->web_view);
            if (WebKitSettings* st = webkit_web_view_get_settings(slot->web_view)) {
                bool ajs = !app->config.disable_js || starts_with(slot->url, "info://");
                webkit_settings_set_enable_javascript(st, ajs);
                webkit_settings_set_enable_javascript_markup(st, ajs);
                webkit_settings_set_enable_webaudio(st, TRUE);
                webkit_settings_set_enable_encrypted_media(st, TRUE);
                webkit_settings_set_auto_load_images(st, !app->config.block_images || starts_with(slot->url, "info://"));
            }
            update_tab_label(slot);
        }
    }
}

void toggle_reader_mode_view(BrowserApp* app, TabSlot* slot) {
    if (!app || !slot || !slot->web_view) return;
    if (slot->reader_active) {
        slot->reader_active = false;
        webkit_web_view_reload(slot->web_view);
        return;
    }
    slot->reader_active = true;
    bool light = is_light_theme(app->config);
    std::string bg = light ? "#f8f9fa" : "#101114";
    std::string fg = light ? "#1e1f24" : "#ebedf0";
    std::string link = light ? "#1a73e8" : "#8ab4f8";
    std::string bdr = light ? "#dadce0" : "#2c2d35";

    std::string js =
        "(function(){"
        "var cand=document.querySelector('article')||document.querySelector('main')||document.querySelector('[role=\"main\"]');"
        "if(!cand){var best=null,bestLen=0;document.querySelectorAll('div,section').forEach(function(el){"
        "var t=(el.innerText||'').trim();if(t.length>bestLen&&el.querySelectorAll('p').length>=2){best=el;bestLen=t.length;}});cand=best||document.body;}"
        "var clone=cand.cloneNode(true);"
        "clone.querySelectorAll('script,style,nav,aside,footer,iframe,noscript,form,button,.ad,.ads').forEach(function(x){x.remove();});"
        "var title=document.title||'Reader View';"
        "document.head.innerHTML='<meta charset=\"utf-8\"><title>'+title+'</title><style>"
        "body{margin:0;padding:42px 24px;background:" + bg + ";color:" + fg + ";font-family:Georgia,serif;font-size:19px;line-height:1.72}"
        ".sr{max-width:740px;margin:0 auto}.sr h1,.sr h2,.sr h3{font-family:sans-serif;line-height:1.3}"
        ".sr img{max-width:100%;height:auto;border-radius:10px}.sr a{color:" + link + "}"
        ".sr pre,.sr code{background:rgba(127,127,127,0.14);padding:2px 6px;border-radius:6px;font-size:15px}"
        ".sr blockquote{border-left:3px solid " + link + ";margin:16px 0;padding-left:16px;opacity:0.85}"
        ".sr-bar{font-family:sans-serif;font-size:13px;padding-bottom:16px;margin-bottom:24px;border-bottom:1px solid " + bdr + ";opacity:0.75}"
        "</style>';"
        "document.body.innerHTML='<div class=\"sr\"><div class=\"sr-bar\">Reader View &middot; Click the Reader icon again to exit</div><h1>'+title+'</h1>'+clone.innerHTML+'</div>';"
        "window.scrollTo(0,0);})();";
    webkit_web_view_evaluate_javascript(slot->web_view, js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
}

void apply_gtk_theme(BrowserApp* app) {
    if (!app->css_provider) return;
    bool light = is_light_theme(app->config);
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", light ? FALSE : TRUE, nullptr);

    const char* css = light ? R"CSS(
window, notebook, scrolledwindow, viewport { background-color: #f4f6f9; color: #202124; }
.tab-strip-scroll, .tab-strip-scroll viewport { background-color: #dde1e7; border: none; }
.tab-strip { background-color: #dde1e7; padding: 7px 10px 0 10px; }
.tab-pill { background-color: transparent; border-radius: 11px 11px 0 0; padding: 5px 7px 5px 12px; margin-right: 3px; }
.tab-pill:hover { background-color: #e8ecf1; }
.tab-pill.tab-active { background-color: #ffffff; }
.tab-pill.tab-incognito { border-top: 2px solid #7c3aed; }
.tab-pill button, .tab-pill label { background: transparent; background-image: none; border: none; color: #202124; box-shadow: none; text-shadow: none; padding: 0; font-size: 12px; }
.tab-pill button.tab-close { border-radius: 999px; padding: 0 5px; color: #5f6368; }
.tab-pill button.tab-close:hover { background-color: #dadce0; color: #202124; }
.nav-toolbar, .find-bar { background-color: #ffffff; border-bottom: 1px solid #d8dde4; padding: 6px 10px; }
.find-bar label { color: #202124; }
.settings-drawer { background-color: #ffffff; color: #202124; border: 1px solid #d8dde4; border-radius: 14px; padding: 16px; box-shadow: 0 10px 28px rgba(0,0,0,0.18); }
.settings-drawer label { color: #202124; }
.settings-drawer combobox button { background-color: #eef1f5; background-image: none; color: #202124; border: 1px solid #d8dde4; border-radius: 10px; padding: 6px 10px; box-shadow: none; text-shadow: none; }
.settings-drawer combobox cellview, .settings-drawer combobox arrow { color: #202124; }
.cmd-list button { background: transparent; background-image: none; border: none; border-radius: 10px; color: #202124; padding: 6px 10px; box-shadow: none; }
.cmd-list button:hover { background-color: #e8ecf1; } .cmd-list label { color: #202124; }
menu { background-color: #ffffff; color: #202124; border: 1px solid #d8dde4; }
menuitem { color: #202124; background-color: transparent; padding: 6px 12px; } menuitem:hover { background-color: #e8ecf1; }
entry.omnibox { background-color: #eef1f5; color: #202124; border: 1px solid transparent; border-radius: 20px; padding: 5px 15px; caret-color: #202124; font-size: 13px; }
entry.omnibox:focus { background-color: #ffffff; border-color: #1a73e8; } entry.omnibox selection { background-color: #1a73e8; color: #ffffff; }
button.icon-btn { background: transparent; background-image: none; border: none; border-radius: 16px; color: #3c4043; padding: 5px 9px; box-shadow: none; text-shadow: none; }
button.icon-btn:hover { background-color: #e8ecf1; } button.icon-btn:disabled { color: #b0b5ba; } button.star-on { color: #1a73e8; }
button.lite-on { background-color: #e8f0fe; color: #1a73e8; font-weight: 700; }
button.inc-on { background-color: #f3e8ff; color: #7c3aed; font-weight: 700; }
.settings-drawer checkbutton, .settings-drawer checkbutton label { color: #202124; }
.settings-drawer button.drawer-btn { background-color: #eef1f5; background-image: none; color: #202124; border: 1px solid #d8dde4; border-radius: 10px; padding: 6px 10px; box-shadow: none; text-shadow: none; }
.settings-drawer button.drawer-btn:hover { background-color: #e2e7ee; border-color: #1a73e8; }
button.accent-btn { background-color: #1a73e8; background-image: none; color: #ffffff; border: none; border-radius: 20px; padding: 7px 18px; font-weight: 600; box-shadow: none; }
progressbar trough { background-color: transparent; border: none; min-height: 2px; } progressbar progress { background-color: #1a73e8; border: none; min-height: 2px; }
)CSS" : R"CSS(
window, notebook, scrolledwindow, viewport { background-color: #0b0b0d; color: #f1f3f4; }
.tab-strip-scroll, .tab-strip-scroll viewport { background-color: #000000; border: none; }
.tab-strip { background-color: #000000; padding: 7px 10px 0 10px; }
.tab-pill { background-color: transparent; border-radius: 11px 11px 0 0; padding: 5px 7px 5px 12px; margin-right: 3px; }
.tab-pill:hover { background-color: #121216; }
.tab-pill.tab-active { background-color: #16161a; }
.tab-pill.tab-incognito { border-top: 2px solid #a78bfa; }
.tab-pill button, .tab-pill label { background: transparent; background-image: none; border: none; color: #e8eaed; box-shadow: none; text-shadow: none; padding: 0; font-size: 12px; }
.tab-pill button.tab-close { border-radius: 999px; padding: 0 5px; color: #9aa0a6; }
.tab-pill button.tab-close:hover { background-color: #2f3138; color: #ffffff; }
.nav-toolbar, .find-bar { background-color: #16161a; border-bottom: 1px solid #2b2b33; padding: 6px 10px; }
.find-bar label { color: #e8eaed; }
.settings-drawer { background-color: #18181d; color: #f1f3f4; border: 1px solid #2e2e36; border-radius: 14px; padding: 16px; box-shadow: 0 10px 30px rgba(0,0,0,0.65); }
.settings-drawer label { color: #f1f3f4; }
.settings-drawer combobox button { background-color: #212126; background-image: none; color: #f1f3f4; border: 1px solid #2e2e36; border-radius: 10px; padding: 6px 10px; box-shadow: none; text-shadow: none; }
.settings-drawer combobox button:hover { background-color: #2a2a32; border-color: #8ab4f8; }
.settings-drawer combobox cellview, .settings-drawer combobox arrow { color: #f1f3f4; }
.cmd-list button { background: transparent; background-image: none; border: none; border-radius: 10px; color: #e8eaed; padding: 6px 10px; box-shadow: none; }
.cmd-list button:hover { background-color: #282830; } .cmd-list label { color: #e8eaed; }
menu { background-color: #18181d; color: #f1f3f4; border: 1px solid #2e2e36; }
menuitem { color: #f1f3f4; background-color: transparent; padding: 6px 12px; } menuitem:hover { background-color: #282832; color: #ffffff; }
tooltip, tooltip box, tooltip label { background-color: #1e1f24; color: #f1f3f4; border-color: #2e2e36; }
entry.omnibox { background-color: #0d0d10; color: #f1f3f4; border: 1px solid #2c2c34; border-radius: 20px; padding: 5px 15px; caret-color: #f1f3f4; font-size: 13px; }
entry.omnibox:focus { background-color: #121216; border-color: #8ab4f8; } entry.omnibox selection { background-color: #8ab4f8; color: #0b0b0d; }
button.icon-btn { background: transparent; background-image: none; border: none; border-radius: 16px; color: #e8eaed; padding: 5px 9px; box-shadow: none; text-shadow: none; }
button.icon-btn:hover { background-color: #282830; } button.icon-btn:disabled { color: #555860; } button.star-on { color: #8ab4f8; }
button.lite-on { background-color: #1f2e47; color: #8ab4f8; font-weight: 700; }
button.inc-on { background-color: #2e1f47; color: #c4b5fd; font-weight: 700; }
.settings-drawer checkbutton, .settings-drawer checkbutton label { color: #f1f3f4; }
.settings-drawer button.drawer-btn { background-color: #212126; background-image: none; color: #f1f3f4; border: 1px solid #2e2e36; border-radius: 10px; padding: 6px 10px; box-shadow: none; text-shadow: none; }
.settings-drawer button.drawer-btn:hover { background-color: #2a2a32; border-color: #8ab4f8; }
button.accent-btn { background-color: #8ab4f8; background-image: none; color: #0b0b0d; border: none; border-radius: 20px; padding: 7px 18px; font-weight: 600; box-shadow: none; }
progressbar trough { background-color: transparent; border: none; min-height: 2px; } progressbar progress { background-color: #8ab4f8; border: none; min-height: 2px; }
)CSS";

    gtk_css_provider_load_from_data(app->css_provider, css, -1, nullptr);
    apply_policies_all_tabs(app);
}

void clear_browser_cookies(BrowserApp* app) {
    if (app->web_context) {
        if (WebKitWebsiteDataManager* dm = webkit_web_context_get_website_data_manager(app->web_context))
            webkit_website_data_manager_clear(dm, WEBKIT_WEBSITE_DATA_COOKIES, 0, nullptr, nullptr, nullptr);
    }
}

struct CookieFetchCtx { BrowserApp* app = nullptr; std::string target_domain; std::function<void()> on_done; };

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
    if (err) { g_error_free(err); if (ctx->on_done) ctx->on_done(); delete ctx; return; }
    if (ctx->target_domain.empty()) {
        ctx->app->cookie_domains.clear();
        for (GList* l = list; l; l = l->next) {
            if (const char* n = webkit_website_data_get_name(static_cast<WebKitWebsiteData*>(l->data)))
                if (*n) ctx->app->cookie_domains.emplace_back(n);
        }
        std::sort(ctx->app->cookie_domains.begin(), ctx->app->cookie_domains.end());
        g_list_free_full(list, reinterpret_cast<GDestroyNotify>(webkit_website_data_unref));
        if (ctx->on_done) ctx->on_done(); delete ctx; return;
    }
    GList* rem = nullptr;
    for (GList* l = list; l; l = l->next) {
        auto* wd = static_cast<WebKitWebsiteData*>(l->data);
        const char* n = webkit_website_data_get_name(wd);
        if (n && ctx->target_domain == n) rem = g_list_prepend(rem, webkit_website_data_ref(wd));
    }
    g_list_free_full(list, reinterpret_cast<GDestroyNotify>(webkit_website_data_unref));
    if (!rem) { if (ctx->on_done) ctx->on_done(); delete ctx; return; }
    webkit_website_data_manager_remove(dm, WEBKIT_WEBSITE_DATA_COOKIES, rem, nullptr, on_cookie_remove_done, ctx);
    g_list_free_full(rem, reinterpret_cast<GDestroyNotify>(webkit_website_data_unref));
}

void refresh_cookie_domains(BrowserApp* app, std::function<void()> on_done) {
    if (!app || !app->web_context) { if (app) app->cookie_domains.clear(); if (on_done) on_done(); return; }
    WebKitWebsiteDataManager* dm = webkit_web_context_get_website_data_manager(app->web_context);
    if (!dm) { if (on_done) on_done(); return; }
    webkit_website_data_manager_fetch(dm, WEBKIT_WEBSITE_DATA_COOKIES, nullptr, on_cookie_fetch_done, new CookieFetchCtx{app, "", std::move(on_done)});
}

void delete_domain_cookies(BrowserApp* app, const std::string& domain, std::function<void()> on_done) {
    if (!app || !app->web_context || domain.empty()) { if (on_done) on_done(); return; }
    WebKitWebsiteDataManager* dm = webkit_web_context_get_website_data_manager(app->web_context);
    if (!dm) { if (on_done) on_done(); return; }
    webkit_website_data_manager_fetch(dm, WEBKIT_WEBSITE_DATA_COOKIES, nullptr, on_cookie_fetch_done, new CookieFetchCtx{app, domain, std::move(on_done)});
}

void update_ram_button(BrowserApp* app) {
    if (!app || !app->ram_btn) return;
    MemoryStats mem = get_memory_stats();
    gtk_button_set_label(GTK_BUTTON(app->ram_btn), (std::to_string(mem.total_mb) + "M").c_str());
    std::string tip = "Real PSS: " + std::to_string(mem.total_mb) + " MB (UI: " +
                      std::to_string(mem.ui_mb) + " MB, WebKit: " +
                      std::to_string(mem.webkit_mb) + " MB)";
    gtk_widget_set_tooltip_text(app->ram_btn, tip.c_str());
}

gboolean on_ram_timer(gpointer user_data) {
    update_ram_button(static_cast<BrowserApp*>(user_data));
    return G_SOURCE_CONTINUE;
}
